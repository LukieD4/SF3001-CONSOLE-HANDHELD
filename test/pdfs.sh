#!/bin/bash
# pdfs.sh OUT NAME... : a few pages of each PDF
O=$1; shift; for k in "$@"; do (FAKES=0 timeout 70 bash test/gomedia.sh p_$k book "/mnt/sdcard/Books/$k.pdf" "${KEYS:-w60 A w50 shot R w60 shot X w60 shot E w10 shot B quit}" 2>&1 | grep -v "front\]\|book:\|leaving\|^==\|^$") & done; wait; python test/tile.py build/look/$O.png 4 $(for k in "$@"; do echo build/media_p_$k; done)
