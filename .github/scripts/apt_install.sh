#!/bin/sh
# apt_install.sh package... : install packages, trying again when download is slow
#
# Mirrors sometimes send data so slowly that the job runs out of time. Timeouts
# of apt do not help, as those only notice when no data comes at all.

ATTEMPTS=3
UPDATE_TIMEOUT=${UPDATE_TIMEOUT:-60}
DOWNLOAD_TIMEOUT=${DOWNLOAD_TIMEOUT:-90}
MIRRORS=${MIRRORS:-/etc/apt/apt-mirrors.txt}

SUDO=
[ "$(id -u)" -eq 0 ] || SUDO=sudo

# finished packages and partial files are kept between attempts
retry()
{
   limit=$1
   shift

   for attempt in $(seq $ATTEMPTS); do
      $SUDO timeout -k 10 "$limit" apt-get -y -o Acquire::Retries=2 -o Acquire::http::Timeout=15 \
         -o Acquire::https::Timeout=15 -o APT::Update::Error-Mode=any "$@" && return 0
      echo "apt-get $1: attempt $attempt of $ATTEMPTS failed"

      # GitHub runners prefer the mirror of Azure, use the others next
      if grep -qs '^http.*//azure\.' "$MIRRORS" && grep -q '^http.*//archive\.' "$MIRRORS"; then
         $SUDO sed -i '/\/\/azure\./d' "$MIRRORS"
      fi
   done

   return 1
}

case " $* " in
   *:i386\ *) $SUDO dpkg --add-architecture i386 || exit 1 ;;
esac

retry "$UPDATE_TIMEOUT" update || exit 1
retry "$DOWNLOAD_TIMEOUT" install --download-only "$@" || exit 1

# without time limit, as stopping dpkg could leave packages half installed
$SUDO apt-get -y install "$@"
