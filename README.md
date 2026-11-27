# esp32_simple_wifi_core

This softwre builds a Simple WiFi Core for an ESP32 chip.

You can configure credentials for an accesspoint to connect to.

If the connect failes for a longer period an accespoint will be started on the ESP32 chip. You can connect to this network an configure new credentials.

If no credentials were applied the accespoint mode can be used to acces the nrtworking functions on the chip.   


# Notes

This commands add support for JSON and for MDNS to the build environment

	idf.py add-dependency espressif/mdns
	idf.py add-dependency cjson
	idf.py update-dependencies
