#!/system/bin/sh
sendevent /dev/input/event6 3 47 0
sendevent /dev/input/event6 3 57 100
sendevent /dev/input/event6 3 48 10
sendevent /dev/input/event6 3 53 551
sendevent /dev/input/event6 3 54 287
sendevent /dev/input/event6 1 330 1
sendevent /dev/input/event6 0 0 0
sleep 0.12
sendevent /dev/input/event6 3 57 -1
sendevent /dev/input/event6 1 330 0
sendevent /dev/input/event6 0 0 0
