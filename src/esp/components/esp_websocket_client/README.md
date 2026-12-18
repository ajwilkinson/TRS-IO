Vendored copy of ESP-IDF v4.4.7 `components/esp_websocket_client` (Apache-2.0).
It overrides the IDF component of the same name.

Local change: adds `crt_bundle_attach` to `esp_websocket_client_config_t` so
`wss://` connections can verify servers against the IDF certificate bundle
(as the newer esp-protocols release of this component does).
