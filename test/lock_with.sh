#!/bin/bash
# lock_with.sh MENU MEDIA NAME golock-arguments... : the 18+ lock tests with these programs (paths under /b). Pictures in build/lock16/NAME
F=$1; M=$2; N=$3; shift 3; cd "$(dirname "$0")/.."; sed "s|cp /b/lock/{front,media} \$M/retroarch/menu/|cp $F \$M/retroarch/menu/front; cp $M \$M/retroarch/menu/media|" test/lock.sh > test/lock_tmp_$N.sh; sed "s|/test/lock.sh|/test/lock_tmp_$N.sh|; s|build/lock/\\\$1|build/lock16/\$1|" test/golock.sh > test/golock_tmp_$N.sh
bash test/golock_tmp_$N.sh $N "$@"; rm test/lock_tmp_$N.sh test/golock_tmp_$N.sh
