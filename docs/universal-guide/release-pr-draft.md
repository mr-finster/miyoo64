# UniversalGuide PAL – PR draft and outstanding gates

Adds an optional localized UniversalGuide for Paper Mario PAL and Ocarina of Time PAL, with shared font and TLS resources, separate per-port progress/settings, automatic progress, external guide catalog and optional local image generation from the player's private PAL ROM. Own guide data and converters are MIT; the shared resource package contains the DejaVu and Mozilla CA licence notices. Neither ROMs nor generated game images are distributed.

Hardware confirmation: the user reports that both ports opened the public catalog, installed their guide and converter, and displayed generated images. The snapshot `hist-1f1e9086468c4048942d4b3fcae63e6e` independently records guide markers, binary hashes and Paper Mario image files. It does not independently establish OoT image locations or persistence of the state files. The two device workarounds are integrated, but the final clean-install candidate is not yet hardware approved.

Offline on the PR candidate: both published guide and converter downloads installed from HTTPS in an initially empty resource root. Converter reuse and local generation passed under QEMU (72 Paper Mario images, three OoT images). ARM builds, standard PAL release gates and standard-package validators passed, including recipe checks and ROM-window scans. The full final test-app packages and shared resources passed their own ROM scans. Both US menu preprocess comparisons, language tests, auto-coverage (241/256 and 127/136), and the three sync checks passed. See `release-validation.md` for limits and logs.

**Production packaging blocker:** the regular PAL standard packages produced by the existing build/pack scripts pass their existing validators but omit `guide_online.sh`, `guide_install.sh`, `guide_converter_install.sh`, `guide_port_roots.tsv`, and `guide_zip_extract`. OoT also omits `oot-standard-symbols.tsv`. Thus those standard packages cannot provide the integrated online/image features. The isolated test packages do include these files. The regular package staging and validators need a targeted change and revalidation before production release; the hardware test ZIPs are therefore candidates, not an assertion that the regular distribution is ready.

Hardware test: install the two isolated test apps and `UniversalGuideReleaseTestResources.zip` into new paths; do not reuse an existing `UniversalGuideReleaseTest` directory. Start each, open the guide, select the online catalog and install the standard guide, then select the image action to install the converter and generate images. Confirm the displayed guide language; mark progress and change a filter, restart, and verify state separately for each port. Compare actual image paths and state files using the read-only commands below. Check first installation succeeds without manually creating directories. Do not copy resulting images or saves into release artifacts.

After the test, the following read-only shell commands print metadata and hashes without modifying the device (only run when the user explicitly connects the device):

```sh
base=/mnt/SDCARD/UniversalGuideReleaseTest
for dir in "$base/guides/PaperMarioPAL/standard/images" /mnt/SDCARD/App/OcarinaOfTimePALGuideReleaseTest/data/guide-images "$base/progress" "$base/settings"; do
  printf '\n--- %s ---\n' "$dir"
  if [ -d "$dir" ]; then find "$dir" -type f -exec sha256sum {} \;; else printf 'missing\n'; fi
done
for f in "$base/guides/PaperMarioPAL/standard/.g314-online" "$base/guides/OcarinaOfTimePAL/standard/.g314-online"; do printf '\n--- %s ---\n' "$f"; if [ -f "$f" ]; then cat "$f"; else printf 'missing\n'; fi; done
```

Compare pre/post-restart hashes separately; a single snapshot alone cannot prove persistence. Actual OoT output depends on the port's configured save directory, so also inspect the app-local data directory if the listed directory is absent.
