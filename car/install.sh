#!/bin/sh
# Installs iPhone mirroring on the head unit over SSH: nbt-aad, airplay-mirrord with its mDNS wrapper, the
# NBT_MIRROR_CMD line in /opt/aa/nbt-aad.env, and the NbtAad iDrive app (Android Auto + "iPhone Mirroring" entries).
#   car/install.sh <dir>     <dir> holds the QNX builds: nbt-aad, airplay-mirrord, libNbtAad.so
# The app's XML, texts and images come from nbt-aad/milestone-7/rhmiapp in this repo.
# Written for a two-node NBT Evo (BMW G30: the HMI runs on hu-omap); see README.md. Needs the master SSH connection
# from check.sh. Backups go to /opt/aa/backup-<date>/ (never under Plugins/: the HMI loads every folder there).
# Undo: copy the backup back, restart the head unit.
set -e
[ -d "$1" ] || { echo "usage: $0 <dir with nbt-aad, airplay-mirrord, libNbtAad.so>"; exit 1; }
BIN=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
APP=$HERE/../nbt-aad/milestone-7/rhmiapp
S="ssh -S $HOME/.ssh/car.sock ${CAR:-root@169.254.199.99}"
H=/net/hu-omap
AA=$H/fs/sda0/opt/aa
PL=$H/fs/sda0/opt/hmi/ID5/data/ro/Plugins/NbtAad
B=$AA/backup-$(date +%Y%m%d-%H%M)

# put <local> <remote>: writes <remote>.new, checks its hash, then renames it over <remote>. Never writes into a file
# in use (HmiMain3D maps libNbtAad.so; nbt-aad may be running): the old inode stays valid until the restart.
put() { $S "cat > $2.new" < "$1"; [ "$($S "cat $2.new" | shasum -a 256 | cut -c1-64)" = "$(shasum -a 256 < "$1" | cut -c1-64)" ] \
        || { echo "copy check failed: $2"; exit 1; }; $S "mv -f $2.new $2"; echo "ok  $2"; }

$S "mount -o remount rw $H/fs/sda0"
$S "on -f $H/ /bin/sh -c 'slay -f nbt-aad airplay-mirrord 2>/dev/null; :'"
$S "mkdir -p $B/Plugins-NbtAad; cp -p $AA/nbt-aad $AA/airplay-mirrord $AA/airplay-mirrord-wrap $AA/nbt-aad.env $B/ 2>/dev/null; cp -p $PL/* $B/Plugins-NbtAad/ 2>/dev/null; ls -l $B $B/Plugins-NbtAad"

put "$BIN/nbt-aad"              $AA/nbt-aad
put "$BIN/airplay-mirrord"      $AA/airplay-mirrord
put "$HERE/airplay-mirrord-wrap" $AA/airplay-mirrord-wrap
$S "grep -q '^NBT_MIRROR_CMD=' $AA/nbt-aad.env 2>/dev/null || echo NBT_MIRROR_CMD=/opt/aa/airplay-mirrord-wrap >> $AA/nbt-aad.env"
$S "on -f $H/ /bin/chmod 755 /opt/aa/nbt-aad /opt/aa/airplay-mirrord /opt/aa/airplay-mirrord-wrap"   # no chmod on hu-jacinto
$S "mkdir -p $PL"
put "$BIN/libNbtAad.so" $PL/libNbtAad.so
for f in NbtAad.manifest NbtAad.xml NbtAad_ALL_Texts.zip NbtAad_ALL_Images.zip; do put "$APP/$f" $PL/$f; done
$S "on -f $H/ /bin/sh -c 'cd /opt/hmi/ID5/data/ro/Plugins/NbtAad && chmod 777 libNbtAad.so NbtAad.manifest NbtAad.xml NbtAad_ALL_Texts.zip NbtAad_ALL_Images.zip'"
$S "ls -l $AA $PL; cat $AA/nbt-aad.env"
echo "Installed. Restart the head unit (hold the volume knob) so iDrive loads the app and nbt-aad."
