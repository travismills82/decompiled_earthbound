#include "import.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    uint8_t *buf=malloc(ROM_BYTES+512);
    FILE *rom=fopen(argv[1],"rb");
    if (!buf || !rom) return 3;
    size_t len=fread(buf,1,ROM_BYTES+512,rom);
    if (fgetc(rom)!=EOF) return 4;
    fclose(rom);
    EbResult result=eb_convert(buf,len,eb_data);
    free(buf);
    char hash[65];
    eb_hash(eb_data,PACK_BYTES,hash);
    printf("%s · %s\n",eb_message(result),hash);
    FILE *ref=fopen(argv[2],"rb");
    if (!ref) return 5;
    for (size_t i=0; i<PACK_BYTES; ++i) {
        if (fgetc(ref)!=eb_data[i]) {
            fprintf(stderr,"Mismatch at byte %zu\n",i);
            return 6;
        }
    }
    if (fgetc(ref)!=EOF) return 7;
    fclose(ref);
    printf("%d aligned resources match the reference port\n",RESOURCE_COUNT);
    return result!=EB_OK;
}
