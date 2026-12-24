# STREX 0.13

- RX.PRG takes long file names from the file selector on AES 4 and
  later (the new AES with SpriNT gives them to programs that say they
  can take them). Run... and Save log... have room for names up to 255
  characters; long names are shortened with "..." in the window title,
  the log's headings and the bar. A folder and name together longer than
  126 characters are refused with an alert. On older AESes nothing
  changes.
- RX.PRG lets the desktop close it on a shutdown or a resolution change
  (AP_TERM), as it already stopped the script and closed when asked.
