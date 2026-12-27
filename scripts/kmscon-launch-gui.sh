#!/bin/sh

if [ "$#" -eq 0 ]; then
	echo "Usage: $0 argument"
	exit 1
fi

# If we are killed with the program, still tell kmscon to come back
trap : HUP INT TERM

# Store our tty number. tmux may have been started on another one
kms_tty=
active_tty_file=/sys/class/tty/tty0/active
if [ -f "$active_tty_file" ]; then
	read -r kms_tty < "$active_tty_file"
	if [ -n "$XDG_VTNR" ] && [ "$TERM_PROGRAM" != tmux ]; then
		kms_tty=tty$XDG_VTNR
	fi
fi

case "${TERM_PROGRAM}" in
tmux) printf '\033Ptmux;\033\033]setBackground\a\033\\' ;;
*) printf '\033]setBackground\a' ;;
esac

# Give time for kmscon to release drm master. Handle old version of sleep
sleep 0.2 || sleep 1

"$@"

# If our tty is not the current one, wait until the user switches back, or until
# our terminal is closed because the session has ended.
if [ -n "${kms_tty}" ]; then
	read -r check_kms_tty < "$active_tty_file"
	while [ "${check_kms_tty}" != "${kms_tty}" ] && [ -t 1 ]; do
		# use inotifywait if available, fallback to plain sleep
		if command -v inotifywait > /dev/null; then
			inotifywait -qq -t 5 -e modify "$active_tty_file"
		else
			sleep 1
		fi
		read -r check_kms_tty < "$active_tty_file"
	done
fi

case "${TERM_PROGRAM}" in
tmux) printf '\033Ptmux;\033\033]setForeground\a\033\\' ;;
*) printf '\033]setForeground\a' ;;
esac
