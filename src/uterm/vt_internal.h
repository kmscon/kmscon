#ifndef UTERM_VT_INTERNAL_H
#define UTERM_VT_INTERNAL_H

#include "input/input.h"
#include "shl/eloop.h"
#include "vt.h"

struct uterm_vt_ops {
	void (*destroy)(struct uterm_vt *vt);
	int (*activate)(struct uterm_vt *vt);
	int (*deactivate)(struct uterm_vt *vt);
	void (*input)(struct uterm_vt *vt, struct input_key_event *ev);
	void (*retry)(struct uterm_vt *vt);
	unsigned int (*get_num)(struct uterm_vt *vt);
	void (*bell)(struct uterm_vt *vt);
	const char *(*get_name)(struct uterm_vt *vt);
	void (*release)(struct uterm_vt *vt);
	int (*restore)(struct uterm_vt *vt);
	int (*set_session)(struct uterm_vt *vt, const char *id);
	int (*open_device)(struct uterm_vt *vt, const char *device, int *fd_id);
	void (*close_device)(struct uterm_vt *vt, int fd, int fd_id);
};

struct uterm_vt {
	struct ev_eloop *eloop;
	struct input *input;

	struct uterm_vt_cb cb;
	void *data;

	bool active;
	bool hup;
	bool fbcon_compat;

	const struct uterm_vt_ops *ops;
};

void vt_cb_activate(struct uterm_vt *vt);
int vt_cb_deactivate(struct uterm_vt *vt, bool force);
void vt_cb_hup(struct uterm_vt *vt);

struct uterm_vt *uterm_vt_real_new(struct ev_eloop *eloop, struct input *input,
				   const char *vt_name);
struct uterm_vt *uterm_vt_fake_new(struct ev_eloop *eloop, struct input *input);
#ifdef BUILD_ENABLE_LIBSEAT
struct uterm_vt *uterm_vt_libseat_new(struct ev_eloop *eloop, struct input *input,
				      const char *vt_name);
#else
static inline struct uterm_vt *uterm_vt_libseat_new(struct ev_eloop *eloop, struct input *input,
						    const char *vt_name)
{
	return NULL;
}
#endif /* BUILD_ENABLE_LIBSEAT */

#endif /* UTERM_VT_INTERNAL_H */
