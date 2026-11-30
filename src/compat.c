/* Safe local shims while the provider-specific image and storage ports are pending. */
#include "model/settings.h"
#include "ui/imagecache.h"
#include <stdarg.h>
#include <stdio.h>
app_settings g_settings={.language=1,.font_size=1};
void console_logf(const char *fmt,...){(void)fmt;}
void console_dbgf(const char *fmt,...){(void)fmt;}
vita2d_texture *imagecache_get(const char *url){(void)url;return NULL;}
