; SpIDE form
form main "STREX" window 616 344 sizable remember open=on_open done=on_main_done drop=on_drop
toolbar bar 0 0 328 24 "=OPEN.IMG ~Add scripts\n=DELETE.IMG ~Take them off the list\n-\n=PLAY.IMG ~Run the picked scripts\n=RUN.IMG ~Run all\n=STOP.IMG ~Stop\n-\n=SAVE.IMG ~Save what they wrote" click=on_bar
label l1 336 6 80 16 "Arguments:"
edit args 424 4 184 16 "" max=60 across=stretch hint="For the script, as after RX NAME"
table list 8 30 600 128 "Script:20\nResult:14\nRC:5>\nTime:9>\nLast line:45" across=stretch down=share click=on_list hint="Double click runs it"
progress done 8 164 408 16 "0 100 1" across=stretch down=share
label what 424 164 184 16 "" across=right down=share
table log 8 186 600 132 "" across=stretch down=share glass=85
label line 8 324 600 16 "" across=stretch down=bottom
