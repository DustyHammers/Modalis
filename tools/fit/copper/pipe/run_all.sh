cd /home/claude/work/copper/pipe
bash ../run_bm.sh 2>&1 | grep -v Warn | grep -v "^SNRE.*json"
python3 tools/h_off_rim.py
for t in "SNRE_CU1_copperL_on_shared 175.5" "SNRE_CU2_copperL_off_shared 175.5" "SNRE_CU3_copperH_on_shared 231" "SNRE_CU4_copperH_off_shared 231"; do set -- $t; python3 tools/derive_arts.py models/$1.json $2; done
