# M0 P2: product main-task stack

The provisioned P1 build booted on 08d1f96b6bb0 and hit the FreeRTOS main-task
stack-overflow check before Wi-Fi started. Its IDF6.0.2/GCC15 ELF shows an
8144-byte entry frame in MqttCredentialStore::load(), versus the product's
6144-byte task allocation (plus a 480-byte app_main frame and nested calls).

Application change: allocate 24576 bytes for main via sdkconfig.defaults.
The existing credential/NVS format and TLS/profile behavior are unchanged.
Log the ESP-IDF stack high-water mark (bytes), free/minimum/largest 8-bit heap
at local readiness, credential-store startup, trusted time and MQTT SUBACK.
The larger validation-suite stacks are not evidence of product readiness.

Validation gate: product descriptor/config/size/hash; real first boot without
stack overflow, usable margins after HTTPS and WSS, backend state/capability
correlation, then one reboot using the durable credential. Preserve the
existing identity and all shared NVS; replace only the application. Do not
regenerate NVS or erase data to recover this stack failure.
