/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LABWC_PORTAL_OUTPUT_BUFFER_H
#define LABWC_PORTAL_OUTPUT_BUFFER_H

struct server;
struct wlr_output;
struct wlr_output_state;

/*
 * Create the portal_output_buffer_manager_v1 global.  Lifetime is tied
 * to wl_display via wl_display_add_destroy_listener.
 */
void portal_output_buffer_manager_create(struct server *server);

/*
 * Give a headless output a primary swapchain in a layout the module can
 * lend (Intel render compression first).  Call before building the
 * output state; it does nothing on other outputs, or when the renderer
 * offers none of those layouts.
 */
void portal_output_buffer_prepare_swapchain(struct wlr_output *output,
	const struct wlr_output_state *state);

#endif /* LABWC_PORTAL_OUTPUT_BUFFER_H */
