#!/bin/sh
# Shows our menu, runs RetroArch for each game, and hands the console back to the stock menu when asked. "start.sh stock" goes straight to the stock menu.
RA=/mnt/sdcard/retroarch
CG=/mnt/sdcard/cubegm
CARDLOG=$RA/logs/last.txt
LOG=/tmp/ra_log.txt	# in memory: the card only records a file's size when it is closed

# keep FILE COPY: adds what is new in FILE to its copy on the card. Copying all of it every time made games stutter.
keep() {
	SEEN=0
	[ -f "$1.seen" ] && read -r SEEN < "$1.seen"
	tail -c +$((SEEN + 1)) "$1" > "$1.new" 2>/dev/null || return
	[ -s "$1.new" ] && cat "$1.new" >> "$2" && echo $((SEEN + $(wc -c < "$1.new"))) > "$1.seen"
}
keep_logs() { keep $LOG $CARDLOG; [ -f /tmp/osd.log ] && keep /tmp/osd.log $RA/logs/battery.txt; }
settle() {	# writes everything out, also the driver's list of used space, which "sync" alone leaves behind after a file was deleted or replaced
	dd if=/dev/null of=$RA/logs/settle conv=notrunc,fsync 2> /dev/null
	sync
}
seconds() { read -r UP REST < /proc/uptime; echo ${UP%.*}; }
use() {	# processor time of every program so far, in 1/100 s
	LINE="use at $(seconds) s:"
	for P in /proc/[0-9]*/stat; do
		read -r A B C D E F G H I J K L M N O REST < $P 2>/dev/null && [ $((N + O)) -gt 9 ] && LINE="$LINE $B$((N + O))"
	done
	echo "$LINE"
}

back() {
	trap - EXIT
	exec 8>&-
	rm -f /tmp/turn	# the original menu only knows its own way up
	[ -p /tmp/osd ] && ( echo "turn 0" > /tmp/osd ) &
	: > /tmp/ra_back
	# Hide autorun until the next power-on. This covers the settings file with a copy in memory; the card is not changed.
	sed 's/<autorun file="[^"]*"/<autorun file=""/' $CG/setting.xml > /tmp/ra_setting.xml &&
		[ -s /tmp/ra_setting.xml ] && mount --bind /tmp/ra_setting.xml $CG/setting.xml
	echo "hand back: settings covered = $(grep -c "$CG/setting.xml" /proc/mounts)" >> $LOG
	keep_logs
	settle
	# icube notices the menu is gone and starts a fresh one
	killall -CONT icube || {
		LD_LIBRARY_PATH=$CG/lib:$CG/usr/lib $CG/icube > /dev/null 2>&1 &
	}
	exit 0
}

killall -STOP icube
# The screen stays open from here on. Without this nobody holds it between two of our programs, and the display may go black for a moment
( : 8<> /dev/fb0 ) 2> /dev/null && exec 8<> /dev/fb0
trap back EXIT
trap 'exit 1' HUP INT TERM
mkdir -p $RA/logs
if [ -f $CARDLOG ]; then	# the last six are kept: a few short starts must not push out the log of a long evening
	for N in 4 3 2 1; do [ -f $RA/logs/previous$N.txt ] && mv -f $RA/logs/previous$N.txt $RA/logs/previous$((N + 1)).txt; done
	[ -f $RA/logs/previous.txt ] && mv -f $RA/logs/previous.txt $RA/logs/previous1.txt
	mv -f $CARDLOG $RA/logs/previous.txt
fi
{ echo "== start: $1"; cat /proc/uptime; } > $LOG 2>&1
{	# beside the menu, which need not wait for it
	uname -a; cat /proc/cpuinfo; free
	echo "== screen"; cat /sys/class/graphics/fb0/virtual_size /sys/class/graphics/fb0/bits_per_pixel
	echo "== devices"; ls /dev
	echo "== mounts"; cat /proc/mounts
	echo "== kernel log"; dmesg | tail -n 60
	B=$RA/logs/battery.txt; [ -f $B ] && [ $(wc -c < $B) -gt 400000 ] && { tail -c 200000 $B > $B.new; mv $B.new $B; }
} >> $LOG 2>&1 &
[ "$1" = stock ] && [ ! -f $RA/menu/lock.txt ] && exit 0	# with a passcode our menu asks for it first
echo 0 > /proc/sys/vm/mmap_min_addr	# lets the PlayStation core use address 0

played() {	# for the menu: how long this game has run, and the time of day, which the console forgets without power
	[ -n "$GAME" ] && { echo $(($(seconds) - FROM)); echo "$GAME"; } > $RA/menu/session.new && mv $RA/menu/session.new $RA/menu/session.txt
	NOW=$(date +%s)
	[ $NOW -gt 1735689600 ] && echo "$NOW 0" > $RA/menu/clock.new && mv $RA/menu/clock.new $RA/menu/clock.txt
}

saver() {	# beside the menu, music, books: the log goes to the card, in case the power goes off there
	( sleep 15; while :; do keep_logs; settle; sleep 60; done ) > /dev/null 2>&1 &
	SAVER=$!
}

# A game that is set aside sleeps in memory while our menu runs (sf3000_joypad.c in RetroArch). PARKED is its process number;
# /tmp/parked tells the menu: number, emulator, game. The pipe /tmp/park takes "go" or "quit".
PARKED=
rm -f /tmp/parked /tmp/park.ok /tmp/park
mknod /tmp/park p
trap : USR1	# RetroArch says that it is asleep: this only ends the "wait"

follow() {	# waits until RetroArch ends or is set aside
	FROM=$(seconds)
	( while sleep 60; do played; keep_logs; settle; done ) > /dev/null 2>&1 &	# in case the power goes off
	SAVER=$!
	while :; do
		wait $PID
		CODE=$?
		[ -e /tmp/park.ok ] && break
		kill -0 $PID 2> /dev/null || break
	done
	kill $SAVER
	if [ -e /tmp/park.ok ]; then
		rm -f /tmp/park.ok
		played
		PARKED=$PID
		printf '%s\n%s\n%s\n' "$PID" "$CORE" "$GAME" > /tmp/parked
		{ use; echo "== game set aside, $(grep MemAvailable /proc/meminfo), its own $(grep VmRSS /proc/$PID/status)"; } >> $LOG
		keep_logs; settle
		return 0
	fi
	[ $CODE = 0 ] && played
	{ use; echo "== RetroArch ended with code $CODE"; } >> $LOG
	keep_logs; settle
	[ $(wc -c < $LOG) -lt 3000000 ] || { : > $LOG; rm -f $LOG.seen; }	# many games in one sitting
	return $CODE
}

go_on() {	# back to the game that is set aside
	PID=$PARKED
	PARKED=
	rm -f /tmp/parked
	{ use; echo "== back to the game"; } >> $LOG
	( echo go > /tmp/park ) &
	WORD=$!
	follow
	CODE=$?
	kill $WORD 2> /dev/null	# only still there if the game was gone
	return $CODE
}

let_go() {	# ends the game that is set aside; it has saved everything already
	[ -n "$PARKED" ] || return
	rm -f /tmp/parked
	( echo quit > /tmp/park ) &
	WORD=$!
	( sleep 8; kill -9 $PARKED ) 2> /dev/null &
	LATE=$!
	while kill -0 $PARKED 2> /dev/null; do wait $PARKED; CODE=$?; done
	kill $WORD $LATE 2> /dev/null
	PARKED=
	echo "== the game that was set aside ended with code $CODE" >> $LOG
	keep_logs; settle
}

retro() {	# retro [emulator game]
	let_go
	echo "== RetroArch $2" >> $LOG
	CORE=$1
	GAME=$2
	use >> $LOG
	[ -f $RA/profile ] && export SF3000_PROFILE=1	# a file with this name turns the speed measurements on
	if [ -n "$2" ]; then export SF3000_PARK=$$; set -- -L "$1" "$2"; else unset SF3000_PARK; set --; fi
	[ -f /tmp/front.cfg ] && set -- --appendconfig /tmp/front.cfg "$@"	# our menu's own settings
	LD_LIBRARY_PATH=/lib:/usr/lib HOME=$RA ./retroarch --verbose --config $RA/retroarch.cfg "$@" >> $LOG 2>&1 &
	PID=$!
	follow
}

cd $RA
SHOW=boot; [ "$1" = stock ] && SHOW=stock
while :; do
	rm -f /tmp/front_run
	keep_logs
	saver
	LD_LIBRARY_PATH=/lib:/usr/lib ./menu/front $SHOW >> $LOG 2>&1
	NEXT=$?
	kill $SAVER
	SHOW=
	case $NEXT in
	10) { read -r CORE; read -r GAME; } < /tmp/front_run
	    retro "$CORE" "$GAME" || SHOW=failed ;;
	11) retro ;;
	12) let_go; break ;;
	15) go_on ;;
	14) use >> $LOG	# pictures, music, films, books
	    while read -r A B C; do [ "$A" = MemAvailable: ] && [ $B -lt 40000 ] && let_go; done < /proc/meminfo	# too little memory for both
	    saver
	    LD_LIBRARY_PATH=/lib:/usr/lib:$CG/usr/lib ./menu/media >> $LOG 2>&1 && SHOW=media || SHOW="media failed"
	    kill $SAVER; { use; echo "== media ended: $SHOW"; } >> $LOG ;;
	13) if [ -e /tmp/rec.on ]; then	# let a recording be finished
		echo "rec off" > /tmp/osd &
		for i in 1 2 3 4 5 6; do [ -e /tmp/rec.on ] && sleep 1; done
	    fi
	    let_go; echo "== restart" >> $LOG; keep_logs; settle
	    mount -o remount,ro /mnt/sdcard	# leaves the card tidy
	    /sbin/reboot -f || reboot -f
	    sleep 5; mount -o remount,rw /mnt/sdcard; SHOW=off ;;	# only gets here if it refused
	*)  echo "== our menu ended with code $NEXT" >> $LOG	# missing or broken: RetroArch, as before
	    retro; break ;;
	esac
done
cat /proc/uptime >> $LOG
dmesg | tail -n 15 >> $LOG
exit 0
