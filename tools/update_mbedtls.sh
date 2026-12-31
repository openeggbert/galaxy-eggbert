#!/usr/bin/env bash
# Brings mbedTLS, the encryption of the Linux version's games through a server, to another release:
#
#     tools/update_mbedtls.sh 4.1.3
#
# It is made of three things that belong together, all in third_party/:
#   mbedtls              its Git version
#   tf-psa-crypto        the part that encrypts, at the commit which that release of mbedTLS names
#   mbedtls-generated    the few files that are not in Git; its makers write them with Python and Perl. They
#                        are copied from the release's archive, so that building the game needs neither.
#
# Nothing is committed. Afterwards build, run the tests (docs/handbook/04-testing.md), change the versions in
# docs/provenance/third-party.md and commit. Needs git, curl, tar with bzip2, sha256sum.
set -euo pipefail
version="${1:?which release? For example 4.1.3}"
cd "$(dirname "${BASH_SOURCE[0]}")/../third_party"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

archive="mbedtls-$version.tar.bz2"
from="https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$version"
curl -fsSL -o "$work/$archive" "$from/$archive"
curl -fsSL -o "$work/sum.txt" "$from/mbedtls-$version-sha256sum.txt"
(cd "$work" && sha256sum --check sum.txt && tar -xjf "$archive")

git -C mbedtls fetch --depth 1 origin tag "mbedtls-$version"
git -C mbedtls checkout --quiet "mbedtls-$version"
crypto="$(git -C mbedtls rev-parse HEAD:tf-psa-crypto)"
git -C tf-psa-crypto fetch --depth 1 origin "$crypto"
git -C tf-psa-crypto checkout --quiet "$crypto"

# Whatever the archive has and Git has not, of the folders the library is built from.
rm -rf mbedtls-generated/mbedtls mbedtls-generated/tf-psa-crypto
copy_new_files() { # <the same folder in the archive> <in Git> <where to>
    mkdir -p "$3"
    for file in "$1"/*.[ch]; do
        [[ -e "$2/${file##*/}" ]] || cp "$file" "$3/"
    done
}
source="$work/mbedtls-$version"
copy_new_files "$source/library" mbedtls/library mbedtls-generated/mbedtls
copy_new_files "$source/tf-psa-crypto/core" tf-psa-crypto/core mbedtls-generated/tf-psa-crypto
echo "$version" > mbedtls-generated/VERSION.txt
echo "mbedTLS $version; the files that are not in Git:"
find mbedtls-generated -name '*.[ch]' | sort
