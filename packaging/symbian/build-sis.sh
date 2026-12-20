#!/bin/sh
# Rockbox for Symbian S60 - make and sign the .sis
# Copyright (C) 2026 Kevin LeBlanc (eggplant48)
#
# usage: build-sis.sh <rockbox build dir>
#
# Needs EPOCROOT, makesis and signsis (GnuPoc provides Linux builds of
# both). Signs with S60_CERT/S60_KEY if set, otherwise makes a
# self-signed certificate once with openssl and keeps it in the build dir.
set -e

BUILDDIR=${1:-.}
HERE=$(cd "$(dirname "$0")" && pwd)

: "${EPOCROOT:?set EPOCROOT to the S60 SDK (with trailing slash)}"

CERT=${S60_CERT:-$BUILDDIR/s60-selfsigned.cer}
KEY=${S60_KEY:-$BUILDDIR/s60-selfsigned.key}

if [ ! -f "$CERT" ] || [ ! -f "$KEY" ]; then
    echo "Making a self-signed certificate in $BUILDDIR"
    # signsis reads PEM; SHA-1 signatures and an RSA key of at most 2048
    # bits are what S60 3rd Edition phones accept. The validity starts in
    # 2008 so a phone whose clock has reset can still install it, and
    # ends before 2038.
    CA=$(mktemp -d)
    : > "$CA/index.txt"
    echo 01 > "$CA/serial"
    cat > "$CA/ca.cnf" <<CNF
[ ca ]
default_ca = s60
[ s60 ]
dir = $CA
database = $CA/index.txt
serial = $CA/serial
new_certs_dir = $CA
policy = any
copy_extensions = none
[ any ]
commonName = supplied
organizationName = optional
countryName = optional
[ req ]
distinguished_name = dn
[ dn ]
CNF
    openssl req -new -newkey rsa:2048 -nodes -keyout "$KEY" -out "$CA/req.csr" \
        -config "$CA/ca.cnf" \
        -subj "/CN=Kevin LeBlanc (eggplant48)/O=Caution Interactive/C=CA"
    openssl ca -batch -selfsign -config "$CA/ca.cnf" -keyfile "$KEY" \
        -in "$CA/req.csr" -out "$CERT.full" -md sha1 -notext \
        -startdate 20080101000000Z -enddate 20371231235959Z
    openssl x509 -in "$CERT.full" -out "$CERT"
    rm -rf "$CA" "$CERT.full"
fi

cd "$BUILDDIR"
# GnuPoc's makesis neither expands $(EPOCROOT) nor takes an output name:
# write a resolved copy of the .pkg and let makesis name the .sis after it
sed "s|\$(EPOCROOT)|${EPOCROOT}|g" "$HERE/sis/rockbox.pkg" > rockbox-s60.pkg
makesis rockbox-s60.pkg
test -f rockbox-s60.sis
signsis rockbox-s60.sis rockbox-s60-signed.sis "$CERT" "$KEY"

echo
echo "Built $BUILDDIR/rockbox-s60-signed.sis"
echo "Install the Open C runtime sis first, then this one."
echo "Copy the .rockbox folder from 'make zip' to the root of the memory card (E:)."
