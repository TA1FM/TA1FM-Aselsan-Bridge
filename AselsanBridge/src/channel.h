#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// ASELSAN 4000 EEPROM. Only the 13-byte channel records and their group sum may change.
namespace Channels {
constexpr int Size=2048, First=0x2e, End=0x535, Count=(End-First)/13;
inline uint16_t word(const uint8_t* b){return (uint16_t(b[0])<<8)|b[1];}
inline uint16_t sum(const uint8_t* b,int begin,int end){
  uint16_t v=0;
  for(int i=begin;i<end;i++)v+=b[i];
  return v;
}
inline bool valid(const uint8_t* b){
  return sum(b,0,5)==word(b+5) && sum(b,8,22)==word(b+22) &&
         sum(b,0x18,End)==word(b+End) && sum(b,0x578,0x5bd)==word(b+0x5bd);
}
inline bool edit(uint8_t* b,int number,long rx,long tx,const char* name){
  if(!valid(b)||number<1||number>Count||!name||strlen(name)>8)return false;
  int a=First+(number-1)*13;
  if((word(b+a)&0x3fff)==0x3fff || (word(b+a+2)&0x3fff)==0x3fff)return false;
  long base=word(b+0x58c)*10L;
  for(int k=0;k<2;k++){
    long hz=k?rx:tx;
    long old=(base+(word(b+a+k*2)&0x3fff))*2500L;
    long w=hz/2500L-base;
    if(hz<144000000 || hz>146000000 || hz%2500 || w<0 || w>=0x3fff || old<136000000 || old>174000000)return false;
  }
  for(size_t i=0;name[i];i++)if(!strchr(" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/",name[i]))return false;
  for(int k=0;k<2;k++){
    int w=(k?rx:tx)/2500L-base;
    b[a+2*k]=(b[a+2*k]&0xc0)|(w>>8);
    b[a+2*k+1]=w&255;
  }
  for(int k=0;k<8;k++)b[a+5+k]=(b[a+5+k]&128)|(k<int(strlen(name))?name[k]:' ');
  uint16_t v=sum(b,0x18,End);
  b[End]=v>>8;b[End+1]=v&255;
  return valid(b);
}
inline bool allowed(const uint8_t* old,const uint8_t* b){
  if(!valid(old)||!valid(b))return false;
  for(int i=0;i<Size;i++){
    if(old[i]==b[i])continue;
    if((i>=First&&i<First+260)||(i>=End&&i<=0x538)||(i>=0x6e0&&i<=0x731)||(i>=0x733&&i<=0x743))continue;
    if(i==0x539 && !((old[i]^b[i])&0xf0))continue;
    return false;
  }
  for(int a=First;a<First+260;a+=13){
    if(!memcmp(old+a,b+a,13))continue;
    for(int offset=0;offset<=2;offset+=2){
      int w=word(b+a+offset)&16383;
      long hz=(word(b+0x58c)*10L+w)*2500L;
      if(w!=16383&&(hz<144000000||hz>146000000))return false;
    }
    if((word(b+a+2)&16383)==16383&&(word(b+a)&16383)!=16383)return false;
  }
  if(memcmp(old+0x6e0,b+0x6e0,82)&&
    (memcmp(b+0x6e0,"AP\1",3)||sum(b,0x6e0,0x730)!=word(b+0x730)))return false;
  if(old[0x733]!=b[0x733]&&(b[0x733]&248)!=160)return false;
  if(memcmp(old+0x734,b+0x734,16)&&(b[0x734]!=72||uint8_t(sum(b,0x734,0x743)+90)!=b[0x743]))return false;
  return true;
}
}
