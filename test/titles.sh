#!/bin/bash
# titles.sh MENU : pauses, presses and news from the message service, while every picture is checked for its title. Four runs at once, under a minute
S="bat 88 mv 1248 charge 1 low 1 light 64 card 1 base 64 menu 1 shots 3 cap 0"; Q="1:$S"; for i in $(seq 1 24); do Q="$Q;1.7:${S/bat 88/bat $((60 + i))}"; done
k() { python test/keys.py "$1" 160; }
run() { [[ $ONLY = *$1* ]] || return; OSDSEQ="$Q" MEDIA=1 RECENT=1 FRONTBIN=$BIN XENV="-E FAKE_STEP=20 -E FAKE_WATCH=1" SETTINGS='intro=0\nsound=1\nlow=1\n' timeout 58 bash test/gofront.sh $T$1 "$(k "$2")" > build/look/titles_$T$1.txt 2>&1; echo "run $1: $(grep -ac 'NO TITLE' build/front_$T$1/log_$T$1.txt) pictures without a title; $(grep -a 'pictures,' build/front_$T$1/log_$T$1.txt | tail -1)"; }
BIN=$1; T=${2:-t}; ONLY=${3:-1 2 3 4}; mkdir -p build/look
run 1 "3*L w60 D w60 U w60 D w40 L w60 R w70 L w90 L w60 D w60 U w50 R w90 R w60 D w60 U w200 L w60 R w60 quit" &
run 2 "12*L w60 D w60 D w60 D w90 D w60 D w60 U w60 U w60 D w400 D w60 U w60 D w60 quit" &
run 3 "12*R w60 D w60 U w70 L w60 R w80 L w60 R w300 L w60 R w60 L w60 L w60 D w60 R w60 quit" &
run 4 "3*L w300 L w300 L w300 R w60 R w60 quit" & wait
