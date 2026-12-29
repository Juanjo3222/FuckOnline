// Release parsing and unzipping on a PC, without touching the network.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "install.h"
bool fo_file_sha256(const char *p, char out[65]) { (void)p; out[0] = 0; return false; }

int main(void) {
    const char *gh = "{\"tag_name\":\"v0.7.0\",\"assets\":[{\"name\":\"a.lock.json\",\"size\":11,\"digest\":\"sha256:aa\","
        "\"browser_download_url\":\"https://x/a.lock.json\"},{\"name\":\"B.zip\",\"uploader\":{\"login\":\"u\"},\"size\":22,"
        "\"digest\":\"sha256:bb22\",\"browser_download_url\":\"https://x/B.zip\"},{\"name\":\"C.nsp\",\"size\":33,\"digest\":null,"
        "\"browser_download_url\":\"https://x/C.nsp\"}]}";
    Asset a;
    assert(fo_find_asset(gh, ".zip", &a) && a.size == 22 && !strcmp(a.sha256, "bb22") && !strcmp(a.tag, "v0.7.0"));
    assert(fo_find_asset(gh, ".nsp", &a) && a.size == 33 && !a.sha256[0] && !strcmp(a.url, "https://x/C.nsp"));
    assert(!fo_find_asset(gh, ".nro", &a) && !fo_find_asset("{}", ".zip", &a));

    assert(!system("rm -rf /tmp/fo-zip && mkdir -p /tmp/fo-zip/src/atmosphere /tmp/fo-zip/sd && cd /tmp/fo-zip/src && "
                   "echo pkg > atmosphere/package3-openpak && python3 -I -c \"import zipfile as z;"
                   "a=z.ZipFile('../ok.zip','w');a.write('atmosphere/package3-openpak');a.close();"
                   "b=z.ZipFile('../bad.zip','w');b.writestr('../escape','x');b.close()\""));
    assert(fo_unzip("/tmp/fo-zip/ok.zip", "/tmp/fo-zip/sd") == 1);
    assert(!system("grep -q pkg /tmp/fo-zip/sd/atmosphere/package3-openpak"));
    assert(fo_unzip("/tmp/fo-zip/bad.zip", "/tmp/fo-zip/sd") == -1);
    assert(system("test -e /tmp/fo-zip/escape"));
    assert(!system("rm -rf /tmp/fo-zip"));
    puts("install tests passed");
}
