#!/bin/bash
cd /home/alternativ/orca/workspaces/nuvio-engine/bunyip
S=/tmp/claude-1000/-home-alternativ-orca-workspaces-nuvio-engine-bunyip/e8cb9c87-a7ad-4f9e-a8ad-15bb8a9fbcf2/scratchpad
: > $S/mut_results.txt
for m in "M1 stop(): no explicit delete of mappings" "M2 portmap_alert ignored" "M3 UPnP always on" "M4 lease never rejects" "M5 stop_stream warms torrent with other streams alive" "M6 reset_deadline restores low_priority instead of dont_download" "M7 invalid explicit index accepted" "M8 subtitles not demoted" "M9 extra prepare keeps upload_mode" "M10 remove_torrent leaves anchors of other streams" "M11 corrupt saved port falls through" "M12 port bind retries on"; do
  python3 $S/mut.py "$m" || { echo "$m: APPLY FAILED" >> $S/mut_results.txt; git checkout -- src; continue; }
  if cmake --build $S/b216 -j 10 > $S/mut_build.log 2>&1; then
    timeout 300 $S/b216/tests/nuvio_engine_tests > $S/mut_run.log 2>&1
    fails=$(grep -c '^FAIL' $S/mut_run.log)
    echo "$m: fails=$fails :: $(grep '^FAIL' $S/mut_run.log | cut -c1-140 | tr '\n' '|')" >> $S/mut_results.txt
  else
    echo "$m: BUILD ERROR" >> $S/mut_results.txt
  fi
  git checkout -- src
done
cmake --build $S/b216 -j 10 > $S/mut_build.log 2>&1
echo ALLDONE >> $S/mut_results.txt
