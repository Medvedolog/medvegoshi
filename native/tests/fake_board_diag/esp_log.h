void fake_diag_log(const char *tag,const char *fmt,...);
#define ESP_LOGW(...) fake_diag_log(__VA_ARGS__)
