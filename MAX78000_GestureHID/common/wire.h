#ifndef WIRE_H
#define WIRE_H
#include <stdint.h>
#include <string.h>
#define WIRE_MAX 600
static inline void wire_u16(uint8_t *p,uint16_t v){p[0]=v;p[1]=v>>8;}
static inline uint16_t wire_get16(const uint8_t *p){return p[0]|((uint16_t)p[1]<<8);}
static inline void wire_u32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=v>>(8*i);}
static inline uint32_t wire_get32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline uint32_t wire_crc(const uint8_t *p,unsigned n){
 static const uint32_t t[16]={0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
 uint32_t c=~0u;while(n--){c^=*p++;c=(c>>4)^t[c&15];c=(c>>4)^t[c&15];}return ~c;
}
static inline unsigned wire_encode(uint8_t *out,uint8_t type,uint8_t channel,uint16_t seq,const void *data,unsigned n){
 if(n>WIRE_MAX)return 0;
 out[0]=0xa5;out[1]=0x5a;out[2]=0xc3;out[3]=0x3c;out[4]=1;out[5]=type;out[6]=channel;out[7]=0;
 wire_u16(out+8,seq);wire_u16(out+10,n);memcpy(out+12,data,n);wire_u32(out+12+n,wire_crc(out+4,n+8));return n+16;
}
#endif
