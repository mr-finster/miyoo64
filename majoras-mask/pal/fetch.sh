#!/bin/bash
set -euo pipefail
mkdir "${1:?new source archive directory}"
cd "$1"
curl -fLSs --retry 2 https://codeload.github.com/zeldaret/mm/tar.gz/bf6bd9d0d3a90fe2f8960e034fbfd328e8bdef22 -o mm.tgz
curl -fLSs --retry 2 https://codeload.github.com/HarbourMasters/2ship2harkinian/tar.gz/b4d0cc5d020bbb8dfc68a80801b1bedc0731dc6f -o xml.tgz
sha256sum -c <<'HASHES'
1131c534e62bf929b0c2a8ed33589b6b93758dcadfeaddc0a06fb74162a894f4  mm.tgz
445eb15a17b0452c086af01ccd34ab9ab142837b7275fd965df90ade18da79a0  xml.tgz
HASHES
