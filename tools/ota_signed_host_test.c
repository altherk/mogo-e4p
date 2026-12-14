// 用临时密钥覆盖真 PSA 验签和镜像约束。/ Exercise real PSA verification and mirror restrictions with ephemeral keys.
#include "ota_signed.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    assert(argc == 4);
    ota_decision_t d;
    pico_release_t r;
    char wire[8193];
    FILE *f = fopen(argv[2], "rb");
    assert(f);
    size_t n = fread(wire,1,sizeof(wire),f);
    fclose(f);
    bool accepted = ota_signed_verify(wire,n,argv[1],"",1800000001,&d,&r);
    if (!strcmp(argv[3],"reject")) { assert(!accepted); return 0; }
    assert(accepted && d.floor.seq == 42);
    if (!strcmp(argv[3],"paused")) { assert(d.paused && !r.url[0]); return 0; }
    assert(!d.paused && d.mirror && !strcmp(r.version,"1.3.3"));
    ota_floor_t floor = d.floor;
    assert(ota_floor_accepts(&floor, &d.floor));
    floor.digest[0] ^= 1;
    assert(!ota_floor_accepts(&floor,&d.floor));
    floor.seq++;
    assert(!ota_floor_accepts(&floor,&d.floor));
    assert(!ota_signed_verify(wire,n,argv[1],"",1800259200,&d,&r));
    assert(!ota_signed_verify(wire,n,argv[1],"",1799999999,&d,&r));
    assert(!ota_signed_verify(wire,n,"",argv[1],1800000001,&d,&r));
    assert(!ota_signed_verify(wire,n-1,argv[1],"",1800000001,&d,&r));
    assert(!ota_signed_verify(wire,8193,argv[1],"",1800000001,&d,&r));
    assert(ota_asset_location("https://asset.cnb.cool/assets/t/ABC-123_x"));
    assert(!ota_asset_location("https://asset.cnb.cool.evil/assets/t/id"));
    assert(!ota_asset_location("https://asset.cnb.cool/assets/t/../x"));
    assert(!ota_asset_location("https://asset.cnb.cool/assets/t/id?x"));
    assert(!ota_asset_location("http://asset.cnb.cool/assets/t/id"));
    puts("PASS: signed stable OTA, validity window, replay floor and restricted redirect");
}
