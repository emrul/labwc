// SPDX-License-Identifier: GPL-2.0-only
#include <drm_fourcc.h>
#include <pixman.h>
#include <stdbool.h>
#include <stdlib.h>
#include <wayland-server-core.h>
#include <wlr/backend/headless.h>
#include <wlr/render/allocator.h>
#include <wlr/render/drm_format_set.h>
#include <wlr/render/swapchain.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_output.h>
#include <wlr/util/log.h>
#include "common/mem.h"
#include "labwc.h"
#include "portal-output-buffer.h"
#include "portal-output-buffer-v1-protocol.h"

/*
 * portal_output_buffer_v1 - lends a remote-desktop host the buffer the
 * compositor rendered for an output, so the host's encoder reads it
 * with no copy.  A capture request parks until the next commit with
 * damage, then sends that commit's buffer and holds a lock on it until
 * the client destroys the frame.  The compositor never waits for the
 * client: it keeps drawing into its free swapchain buffers.
 *
 * Bootstrap: a client's first request for an output completes on the
 * next commit, damaged or not, and schedules one.  A client bootstraps
 * again after a mode change, and after a damaged commit that landed
 * while it had no request parked on the output (the host holds its
 * request while its encoder is busy), so the last update of a burst
 * reaches it without waiting for more damage.  Every other request
 * waits for real damage, so an idle output stays commit-free.
 */

#define PORTAL_OUTPUT_BUFFER_VERSION 2

/*
 * Leases per output.  With the front buffer and the next draw this
 * fills WLR_SWAPCHAIN_CAP (4), so a lease never takes a buffer the
 * compositor needs.
 */
#define MAX_CAPTURE_SLOTS 2

/*
 * The only layout the swapchain is pinned to: Intel Y-tiled render
 * compression without the clear-colour plane, the layout measured on
 * the iHD encoder.  Other layouts are lent only where the renderer
 * chose them unasked.
 */
#define PINNED_MODIFIER I915_FORMAT_MOD_Y_TILED_GEN12_RC_CCS

struct capture_frame {
	struct wl_resource *resource;
	struct wl_list link; /* manager.frames */
	struct wlr_output *output;
	struct wl_client *client;
	struct wlr_buffer *buffer;
	bool initial;
	bool parked;
	struct wl_listener commit;
	struct wl_listener output_destroy;
};

/* A client's state for one output, kept on its bound manager. */
struct bootstrap_entry {
	struct wlr_output *output;
	/* A damaged commit landed while no request was parked. */
	bool missed;
	struct wl_list link; /* client_state.outputs */
};

struct client_state {
	struct wl_client *client;
	struct wl_list link; /* manager.clients */
	struct wl_list outputs; /* bootstrap_entry.link */
};

struct output_watch {
	struct wlr_output *output;
	/* A swapchain no lendable layout could replace; not retried. */
	struct wlr_swapchain *unpinnable;
	struct wl_list link; /* manager.watches */
	struct wl_listener commit;
	struct wl_listener destroy;
};

static struct portal_output_buffer_manager {
	struct wl_global *global;
	struct wl_listener on_display_destroy;
	struct wl_list frames;
	struct wl_list clients;
	struct wl_list watches;
} manager;

static struct client_state *
client_state_for(struct wl_client *client)
{
	struct client_state *state;
	wl_list_for_each(state, &manager.clients, link) {
		if (state->client == client) {
			return state;
		}
	}
	return NULL;
}

static struct bootstrap_entry *
bootstrap_entry_for(struct client_state *state, struct wlr_output *output)
{
	struct bootstrap_entry *entry;
	wl_list_for_each(entry, &state->outputs, link) {
		if (entry->output == output) {
			return entry;
		}
	}
	return NULL;
}

static bool
client_bootstrapped(struct client_state *state, struct wlr_output *output)
{
	struct bootstrap_entry *entry = bootstrap_entry_for(state, output);
	return entry && !entry->missed;
}

/*
 * Marked on delivery: a bootstrap request that never completes stays a
 * bootstrap, so the next request does not wait for damage.
 */
static void
mark_bootstrapped(struct wl_client *client, struct wlr_output *output)
{
	struct client_state *state = client_state_for(client);
	if (!state) {
		return;
	}
	struct bootstrap_entry *entry = bootstrap_entry_for(state, output);
	if (!entry) {
		entry = znew(*entry);
		entry->output = output;
		wl_list_insert(&state->outputs, &entry->link);
	}
	entry->missed = false;
}

static void
clear_bootstrapped(struct wlr_output *output)
{
	struct client_state *state;
	wl_list_for_each(state, &manager.clients, link) {
		struct bootstrap_entry *entry, *tmp;
		wl_list_for_each_safe(entry, tmp, &state->outputs, link) {
			if (entry->output == output) {
				wl_list_remove(&entry->link);
				free(entry);
			}
		}
	}
}

static bool
client_parked(struct wl_client *client, struct wlr_output *output)
{
	struct capture_frame *frame;
	wl_list_for_each(frame, &manager.frames, link) {
		if (frame->client == client && frame->output == output
				&& frame->parked) {
			return true;
		}
	}
	return false;
}

static bool
commit_has_damage(const struct wlr_output_event_commit *event)
{
	return !(event->state->committed & WLR_OUTPUT_STATE_DAMAGE)
		|| pixman_region32_not_empty(&event->state->damage);
}

static bool
commit_has_buffer(const struct wlr_output_event_commit *event)
{
	return (event->state->committed & WLR_OUTPUT_STATE_BUFFER)
		&& event->state->buffer;
}

static void
handle_watch_commit(struct wl_listener *listener, void *data)
{
	struct output_watch *watch = wl_container_of(listener, watch, commit);
	const struct wlr_output_event_commit *event = data;
	uint32_t reconfigured = WLR_OUTPUT_STATE_MODE | WLR_OUTPUT_STATE_ENABLED;
	if (event->state->committed & reconfigured) {
		/* A new picture: every client owes a fresh bootstrap. */
		clear_bootstrapped(watch->output);
		watch->unpinnable = NULL;
		return;
	}
	if (!commit_has_buffer(event) || !commit_has_damage(event)) {
		return;
	}
	/*
	 * The watch is registered before any frame listener on this
	 * output, so a request this commit answers still counts as
	 * parked here.
	 */
	struct client_state *state;
	wl_list_for_each(state, &manager.clients, link) {
		struct bootstrap_entry *entry =
			bootstrap_entry_for(state, watch->output);
		if (entry && !client_parked(state->client, watch->output)) {
			entry->missed = true;
		}
	}
}

static void
handle_watch_destroy(struct wl_listener *listener, void *data)
{
	struct output_watch *watch = wl_container_of(listener, watch, destroy);
	clear_bootstrapped(watch->output);
	wl_list_remove(&watch->commit.link);
	wl_list_remove(&watch->destroy.link);
	wl_list_remove(&watch->link);
	free(watch);
}

static struct output_watch *
ensure_watch(struct wlr_output *output)
{
	struct output_watch *watch;
	wl_list_for_each(watch, &manager.watches, link) {
		if (watch->output == output) {
			return watch;
		}
	}
	watch = znew(*watch);
	watch->output = output;
	watch->commit.notify = handle_watch_commit;
	watch->destroy.notify = handle_watch_destroy;
	wl_list_insert(&manager.watches, &watch->link);
	wl_signal_add(&output->events.commit, &watch->commit);
	wl_signal_add(&output->events.destroy, &watch->destroy);
	return watch;
}

static void
finish_request(struct capture_frame *frame)
{
	if (!frame->parked) {
		return;
	}
	wl_list_remove(&frame->commit.link);
	wlr_output_lock_attach_render(frame->output, false);
	frame->parked = false;
}

static void
frame_resource_destroy(struct wl_resource *resource)
{
	struct capture_frame *frame = wl_resource_get_user_data(resource);
	if (!frame) {
		return;
	}
	finish_request(frame);
	if (frame->output) {
		wl_list_remove(&frame->output_destroy.link);
	}
	if (frame->buffer) {
		wlr_buffer_unlock(frame->buffer);
	}
	wl_list_remove(&frame->link);
	free(frame);
}

static void
handle_frame_destroy(struct wl_client *client, struct wl_resource *resource)
{
	wl_resource_destroy(resource);
}

static const struct portal_output_buffer_frame_v1_interface frame_impl = {
	.destroy = handle_frame_destroy,
};

static void
handle_frame_output_destroy(struct wl_listener *listener, void *data)
{
	struct capture_frame *frame =
		wl_container_of(listener, frame, output_destroy);
	if (frame->parked) {
		finish_request(frame);
		portal_output_buffer_frame_v1_send_unavailable(frame->resource);
	}
	wl_list_remove(&frame->output_destroy.link);
	frame->output = NULL;
}

static bool
lendable(const struct wlr_dmabuf_attributes *attrs, uint32_t version)
{
	if (attrs->format != DRM_FORMAT_XRGB8888) {
		return false;
	}
	if (attrs->n_planes == 1) {
		return attrs->modifier == DRM_FORMAT_MOD_LINEAR
			|| attrs->modifier == I915_FORMAT_MOD_Y_TILED;
	}
	/* Main and aux planes; the plane event arrived in version 2. */
	return attrs->n_planes == 2
		&& attrs->modifier == I915_FORMAT_MOD_Y_TILED_GEN12_RC_CCS
		&& version >= PORTAL_OUTPUT_BUFFER_FRAME_V1_PLANE_SINCE_VERSION;
}

static void
handle_frame_commit(struct wl_listener *listener, void *data)
{
	struct capture_frame *frame = wl_container_of(listener, frame, commit);
	const struct wlr_output_event_commit *event = data;
	uint32_t reconfigured = WLR_OUTPUT_STATE_MODE | WLR_OUTPUT_STATE_ENABLED;
	if (event->state->committed & reconfigured) {
		/*
		 * A modeset carries an empty buffer from the default
		 * swapchain, not a picture.  The request waits for the
		 * first render at the new mode instead, damaged or not.
		 */
		frame->initial = true;
		return;
	}
	if (!commit_has_buffer(event)) {
		return;
	}
	if (!frame->initial && !commit_has_damage(event)) {
		return;
	}
	struct wlr_buffer *buffer = event->state->buffer;
	struct wlr_dmabuf_attributes attrs;
	finish_request(frame);
	if (!wlr_buffer_get_dmabuf(buffer, &attrs) || !lendable(&attrs,
			wl_resource_get_version(frame->resource))) {
		portal_output_buffer_frame_v1_send_unavailable(frame->resource);
		return;
	}
	frame->buffer = wlr_buffer_lock(buffer);
	for (int i = 1; i < attrs.n_planes; i++) {
		portal_output_buffer_frame_v1_send_plane(frame->resource,
			attrs.fd[i], attrs.stride[i], attrs.offset[i]);
	}
	portal_output_buffer_frame_v1_send_ready(frame->resource, attrs.fd[0],
		attrs.width, attrs.height, attrs.format, attrs.modifier >> 32,
		attrs.modifier & 0xffffffff, attrs.stride[0], attrs.offset[0]);
	/* Later requests from this client wait for damage. */
	mark_bootstrapped(frame->client, frame->output);
}

static void
handle_capture(struct wl_client *client, struct wl_resource *manager_resource,
		uint32_t id, struct wl_resource *output_resource)
{
	struct wl_resource *resource = wl_resource_create(client,
		&portal_output_buffer_frame_v1_interface,
		wl_resource_get_version(manager_resource), id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(resource, &frame_impl, NULL,
		frame_resource_destroy);
	struct wlr_output *output = wlr_output_from_resource(output_resource);
	if (!output || !output->enabled
			|| output->transform != WL_OUTPUT_TRANSFORM_NORMAL) {
		portal_output_buffer_frame_v1_send_unavailable(resource);
		return;
	}
	unsigned int slots = 0;
	struct capture_frame *other;
	wl_list_for_each(other, &manager.frames, link) {
		slots += other->output == output;
	}
	if (slots >= MAX_CAPTURE_SLOTS) {
		portal_output_buffer_frame_v1_send_busy(resource);
		return;
	}
	struct client_state *state = wl_resource_get_user_data(manager_resource);
	ensure_watch(output);
	struct capture_frame *frame = znew(*frame);
	frame->resource = resource;
	frame->output = output;
	frame->client = client;
	frame->initial = !state || !client_bootstrapped(state, output);
	frame->parked = true;
	frame->commit.notify = handle_frame_commit;
	frame->output_destroy.notify = handle_frame_output_destroy;
	wl_resource_set_user_data(resource, frame);
	wl_list_insert(&manager.frames, &frame->link);
	wl_signal_add(&output->events.commit, &frame->commit);
	wl_signal_add(&output->events.destroy, &frame->output_destroy);
	/* Render into the swapchain, never scan a client buffer out. */
	wlr_output_lock_attach_render(output, true);
	if (frame->initial) {
		wlr_output_schedule_frame(output);
	}
}

static const struct portal_output_buffer_manager_v1_interface manager_impl = {
	.capture = handle_capture,
};

static void
client_state_destroy(struct wl_resource *resource)
{
	struct client_state *state = wl_resource_get_user_data(resource);
	if (!state) {
		return;
	}
	struct bootstrap_entry *entry, *tmp;
	wl_list_for_each_safe(entry, tmp, &state->outputs, link) {
		wl_list_remove(&entry->link);
		free(entry);
	}
	wl_list_remove(&state->link);
	free(state);
}

static void
manager_bind(struct wl_client *client, void *data, uint32_t version,
		uint32_t id)
{
	struct wl_resource *resource = wl_resource_create(client,
		&portal_output_buffer_manager_v1_interface, version, id);
	if (!resource) {
		wl_client_post_no_memory(client);
		return;
	}
	struct client_state *state = znew(*state);
	state->client = client;
	wl_list_init(&state->outputs);
	wl_list_insert(&manager.clients, &state->link);
	wl_resource_set_implementation(resource, &manager_impl, state,
		client_state_destroy);
}

static void
handle_display_destroy(struct wl_listener *listener, void *data)
{
	wl_list_remove(&manager.on_display_destroy.link);
	wl_global_destroy(manager.global);
	manager.global = NULL;
}

void
portal_output_buffer_manager_create(struct server *server)
{
	wl_list_init(&manager.frames);
	wl_list_init(&manager.clients);
	wl_list_init(&manager.watches);
	manager.global = wl_global_create(server->wl_display,
		&portal_output_buffer_manager_v1_interface,
		PORTAL_OUTPUT_BUFFER_VERSION, NULL, manager_bind);
	if (!manager.global) {
		wlr_log(WLR_ERROR, "unable to create portal output buffer manager");
		return;
	}
	manager.on_display_destroy.notify = handle_display_destroy;
	wl_display_add_destroy_listener(server->wl_display,
		&manager.on_display_destroy);
}

static bool
format_has(const struct wlr_drm_format *format, uint64_t modifier)
{
	for (size_t i = 0; i < format->len; i++) {
		if (format->modifiers[i] == modifier) {
			return true;
		}
	}
	return false;
}

static bool
swapchain_passes_test(struct wlr_output *output,
		struct wlr_swapchain *swapchain,
		const struct wlr_output_state *state)
{
	struct wlr_buffer *buffer = wlr_swapchain_acquire(swapchain);
	if (!buffer) {
		return false;
	}
	struct wlr_output_state copy = *state;
	copy.committed |= WLR_OUTPUT_STATE_BUFFER;
	copy.buffer = buffer;
	bool ok = wlr_output_test_state(output, &copy);
	wlr_buffer_unlock(buffer);
	return ok;
}

/*
 * wlroots picks the primary swapchain from every modifier the renderer
 * can draw, and on Intel the allocator then takes render compression
 * with a clear-colour plane, which the iHD encoder cannot import.  Pin
 * a headless output's swapchain to PINNED_MODIFIER where the renderer
 * offers it, and leave it untouched elsewhere (a lease then answers
 * unavailable unless the default happens to be lendable).  The
 * swapchain stays output->swapchain, so wlroots still reuses it while
 * the size and format hold, and replaces it on a mode change; this then
 * pins the replacement on the next frame.
 *
 * The outcome is logged at WLR_INFO, as the other portal modules log
 * their one-time setup: it is a fact, not a fault.
 */
void
portal_output_buffer_prepare_swapchain(struct wlr_output *output,
		const struct wlr_output_state *state)
{
	if (!wlr_output_is_headless(output) || !output->allocator) {
		return;
	}
	if (!wlr_output_configure_primary_swapchain(output, state,
			&output->swapchain)) {
		return;
	}
	struct wlr_swapchain *current = output->swapchain;
	if (current->format.format != DRM_FORMAT_XRGB8888
			|| current->format.len <= 1) {
		return;
	}
	struct output_watch *watch = ensure_watch(output);
	if (watch->unpinnable == current) {
		return;
	}
	watch->unpinnable = current;
	uint64_t modifier = PINNED_MODIFIER;
	if (!format_has(&current->format, modifier)) {
		wlr_log(WLR_INFO, "output %s: the renderer offers no Intel "
			"RC_CCS layout; primary swapchain left as chosen",
			output->name);
		return;
	}
	struct wlr_drm_format pinned = {
		.format = current->format.format,
		.len = 1,
		.capacity = 1,
		.modifiers = &modifier,
	};
	struct wlr_swapchain *swapchain = wlr_swapchain_create(
		output->allocator, current->width, current->height, &pinned);
	if (!swapchain || !swapchain_passes_test(output, swapchain, state)) {
		wlr_swapchain_destroy(swapchain);
		wlr_log(WLR_INFO, "output %s: an RC_CCS swapchain failed; "
			"primary swapchain left as chosen", output->name);
		return;
	}
	wlr_log(WLR_INFO, "output %s: primary swapchain pinned to XRGB8888 "
		"modifier 0x%016llx for portal capture", output->name,
		(unsigned long long)modifier);
	watch->unpinnable = NULL;
	wlr_swapchain_destroy(output->swapchain);
	output->swapchain = swapchain;
}
