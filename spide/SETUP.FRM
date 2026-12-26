; SpIDE form
form setup "Settings" dialog 352 168 open=on_setup_open
label l1 16 18 152 16 "Memory of a script:"
spin memory 176 16 96 16 "0 16384 256" hint="In KB. 0: as much as there is"
label l2 280 18 24 16 "KB"
label l3 16 46 152 16 "Commands go first to:"
edit host 176 46 120 16 "" max=10 hint="A port such as SPIDE.1. Empty: REXX"
check expect 16 74 320 16 "Compare with NAME.OUT if it is there"
check go_on 16 96 320 16 "Go on after one that has failed"
button ok 72 132 88 16 "OK" default close click=on_setup_ok
button cancel 192 132 88 16 "Cancel" cancel close
