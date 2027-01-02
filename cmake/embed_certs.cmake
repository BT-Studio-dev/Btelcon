# Writes the certificate bundle as a C array (run by the build: cmake -DIN=cacert.pem -DOUT=falcon_cacert.inc -P embed_certs.cmake).
file(READ "${IN}" hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
file(WRITE "${OUT}" "${bytes}0x00\n")
