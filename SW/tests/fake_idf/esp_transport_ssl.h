#pragma once
// Only linked into cloud_exchange_tests. The firmware uses the real SDK.
using esp_transport_handle_t=struct FakeTls*;
esp_transport_handle_t esp_transport_ssl_init();
void esp_transport_ssl_set_cert_data(esp_transport_handle_t,const char*,int);
int esp_transport_connect(esp_transport_handle_t,const char*,int,int);
int esp_transport_write(esp_transport_handle_t,const char*,int,int);
int esp_transport_read(esp_transport_handle_t,char*,int,int);
int esp_transport_close(esp_transport_handle_t);
int esp_transport_destroy(esp_transport_handle_t);
