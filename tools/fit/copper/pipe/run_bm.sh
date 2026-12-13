cd /home/claude/work/copper/pipe
python3 tools/bandmatch.py models/SNRE_CU2_copperL_off_shared.json head SNRE_CU2_copperL_off 5
python3 tools/bandmatch.py models/SNRE_CU2_copperL_off_shared.json rim RIM_CU2_copperL_off_shot 1
python3 tools/bandmatch.py models/SNRE_CU1_copperL_on_shared.json head SNRE_CU1_copperL_on 5
python3 tools/bandmatch.py models/SNRE_CU1_copperL_on_shared.json rim RIM_CU1_copperL_on_shot 1
python3 tools/bandmatch.py models/SNRE_CU3_copperH_on_shared.json head SNRE_CU3_copperH_on 4
python3 tools/bandmatch.py models/SNRE_CU3_copperH_on_shared.json rim RIM_CU3_copperH_on_shot 1
python3 tools/bandmatch.py models/SNRE_CU4_copperH_off_shared.json head SNRE_CU4_copperH_off 4
python3 tools/evalm.py SNRE_CU1_copperL_on_shared SNRE_CU1_copperL_on RIM_CU1_copperL_on_shot 5
python3 tools/evalm.py SNRE_CU2_copperL_off_shared SNRE_CU2_copperL_off RIM_CU2_copperL_off_shot 5
python3 tools/evalm.py SNRE_CU3_copperH_on_shared SNRE_CU3_copperH_on RIM_CU3_copperH_on_shot 4
python3 tools/evalm.py SNRE_CU4_copperH_off_shared SNRE_CU4_copperH_off RIM_CU3_copperH_on_shot 4
