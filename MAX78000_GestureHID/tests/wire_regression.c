#include <stdio.h>
#include "wire.h"
static uint32_t reference(const uint8_t *p,unsigned n){uint32_t c=~0u;while(n--){c^=*p++;for(int i=0;i<8;i++)c=(c>>1)^((c&1)?0xedb88320u:0);}return ~c;}
int main(void){uint8_t p[600],b[616];for(int i=0;i<600;i++)p[i]=(uint8_t)(i*37+19);if(wire_crc((const uint8_t*)"123456789",9)!=0xcbf43926u)return 1;for(unsigned n=0;n<=600;n++){if(wire_crc(p,n)!=reference(p,n))return 2;if(wire_encode(b,4,2,123,p,n)!=n+16)return 3;if(wire_get32(b+12+n)!=reference(b+4,n+8))return 4;}puts("PASS: C firmware CRC standard vector and 601 packet lengths against independent bitwise reference");return 0;}
