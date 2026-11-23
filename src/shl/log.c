/*
 * Log/Debug Interface
 * Copyright (c) 2011-2012 David Herrmann <dh.herrmann@googlemail.com>
 * Dedicated to the Public Domain
 */

/*
 * Log/Debug API, C side
 * The logger is written in Rust (log.rs). Stable Rust can't define variadic
 * functions, so the printf-like functions are here: they format the message
 * and pass it to log_write().
 * They preserve errno, so they can be used in error paths.
 */

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "githead.h"
#include "log.h"
#include "misc.h"

const char *LOG_SUBSYSTEM = NULL;

SHL_EXPORT
void log_submit(enum log_severity level, const char *subs, const char *format, va_list args)
{
	int saved_errno = errno;
	char buf[512];
	char *msg = buf;
	va_list copy;
	int len;

	if (!log_enabled(level))
		return;

	va_copy(copy, args);
	len = vsnprintf(buf, sizeof(buf), format, copy);
	va_end(copy);

	if (len >= (int)sizeof(buf)) {
		/* restore errno for %m */
		errno = saved_errno;
		if (vasprintf(&msg, format, args) < 0)
			msg = NULL;
	}

	if (len >= 0 && msg)
		log_write(level, subs, msg);

	if (msg != buf)
		free(msg);

	errno = saved_errno;
}

SHL_EXPORT
void log_format(enum log_severity level, const char *subs, const char *format, ...)
{
	va_list list;

	va_start(list, format);
	log_submit(level, subs, format, list);
	va_end(list);
}

void log_print_init(const char *appname)
{
	if (!appname)
		appname = "<unknown>";
	log_format(LOG_NOTICE, "log", "%s Revision %s %s %s\n", appname, shl_git_head, __DATE__,
		   __TIME__);
}
