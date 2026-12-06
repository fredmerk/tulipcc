# Security audit

Status: planned. Map trust boundaries and inputs: network, MIDI, files, scripts, firmware updates, native extensions and external services. Review validation, authentication, transport, secrets, update integrity, dependency vulnerabilities and recovery. Use local or authorized test environments only; no production probing. Record evidence, affected versions and remediation criteria.

## Network and update security review — 2026-12-06
Selected manual source review; no live network tests or exploitation. Severity provisional; actual bootloader configuration not verified.

| ID | Evidence | Risk / recommended validation |
|---|---|---|
| SEC-001 | shared/py/tuliprequests.py:122-123 TLS CERT_NONE | Critical investigation: unauthenticated HTTPS on ESP32, including update downloads. Require trusted CA and hostname verification, test invalid certificates and clock handling. Windows win_http.c:58-72 uses WinHTTP secure flag without explicit certificate bypass. |
| SEC-002 | shared/py/tulip.py:297-311 streams firmware to OTA then sets boot; no explicit status, authenticated digest, signature or expected length check in this function | Critical conditional: verify ESP-IDF secure boot, image validation and rollback configuration; signed update manifest and bounded verified download. Do not infer arbitrary firmware execution without checking boot protections. |
| SEC-003 | shared/py/world.py:133-143 downloads and extracts TAR; tulip.py:489-517 uses archive paths directly | High: extraction not confined to destination; validate normalized paths, entry types, quotas and overwrite policy, stage extraction. Test in isolated temporary directory. |
| SEC-004 | tulip.py:278-319 writes system partition directly and continues after exceptions | High: interrupted or incompatible system update; design recovery and firmware/system compatibility checks. |
| SEC-005 | tuliprequests.py:173-195 recursive redirects reuse headers, omit timeout argument | High: enforce redirect limit, HTTPS policy and origin-sensitive credentials. |
| SEC-006 | win_http.c:94-112 grows response buffer without explicit bound; world.py:133-134 saves response without explicit quota | High: memory/storage exhaustion; bound sizes and verify expected lengths. |
| SEC-007 | tuliprequests.py:186-188 only catches OSError; tulip.py:297-315 lacks explicit response close/finally | Medium: cleanup on parser/transfer errors; test malformed responses and interrupted downloads. |
| SEC-008 | shared/py/_boot.py:43 marks app valid | Medium: establish ordering relative to audio, filesystem and UI readiness; verify rollback configuration and failure recovery. |
| SEC-009 | esp32s3/network_wlan.c:241 WIFI_STORAGE_RAM | Investigation: positive driver credential storage policy; inspect user configuration, provisioning, logging, NVS encryption and active services. |

Next: inspect effective sdkconfig, bootloader secure boot/flash encryption/rollback, service exposure and startup scripts, pinned dependency advisories, AMY network parsers and server-side authorization separately. Proposed offline-first policy, opt-in networking, authenticated TLS, signed firmware/system manifests, transactional updates, bounded file imports and secret handling. Do not enable irreversible eFuse settings during audit. No source changes, no firmware flashing, no live tests. Findings are not a complete security assessment.
