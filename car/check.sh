#!/bin/sh
# Read-only look at the head unit: what is installed, what runs, and sha256 of the files install.sh writes.
# First open a master SSH connection (the unit runs OpenSSH 5.2, ENET cable, link-local address):
#   ssh -M -S ~/.ssh/car.sock -o ControlPersist=yes -o HostKeyAlgorithms=+ssh-rsa -m hmac-sha1 root@169.254.199.99
# Hashes are computed here (hu-omap has no sha256). Changes nothing on the car.
S="ssh -S $HOME/.ssh/car.sock ${CAR:-root@169.254.199.99}"
H=/net/hu-omap
$S "uname -a; ls -l $H/fs/sda0/opt/aa $H/fs/sda0/opt/hmi/ID5/data/ro/Plugins/NbtAad 2>&1; cat $H/fs/sda0/opt/aa/nbt-aad.env 2>&1; \
    on -f $H/ pidin ar 2>&1 | grep -iE 'nbt-aad|airplay|HmiMain'"
for f in opt/aa/nbt-aad opt/aa/airplay-mirrord opt/aa/airplay-mirrord-wrap opt/hmi/ID5/data/ro/Plugins/NbtAad/libNbtAad.so \
         opt/hmi/ID5/data/ro/Plugins/NbtAad/NbtAad.xml; do
    printf '%s  /%s\n' "$($S "cat $H/fs/sda0/$f" 2>/dev/null | shasum -a 256 | cut -c1-64)" "$f"
done
