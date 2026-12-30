/* SHA-256 (FIPS 180-4), local implementation to avoid runtime crypto dependencies. */
static uint32_t ror32(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static void sha256_block(uint32_t h[8],const unsigned char b[64]){
 static const uint32_t k[64]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 uint32_t w[64],a,b0,c,d,e,f,g,z,t1,t2;unsigned i;
 for(i=0;i<16;i++)w[i]=((uint32_t)b[4*i]<<24)|((uint32_t)b[4*i+1]<<16)|((uint32_t)b[4*i+2]<<8)|b[4*i+3];
 for(;i<64;i++)w[i]=w[i-16]+(ror32(w[i-15],7)^ror32(w[i-15],18)^(w[i-15]>>3))+w[i-7]+(ror32(w[i-2],17)^ror32(w[i-2],19)^(w[i-2]>>10));
 a=h[0];b0=h[1];c=h[2];d=h[3];e=h[4];f=h[5];g=h[6];z=h[7];
 for(i=0;i<64;i++){t1=z+(ror32(e,6)^ror32(e,11)^ror32(e,25))+((e&f)^(~e&g))+k[i]+w[i];t2=(ror32(a,2)^ror32(a,13)^ror32(a,22))+((a&b0)^(a&c)^(b0&c));z=g;g=f;f=e;e=d+t1;d=c;c=b0;b0=a;a=t1+t2;}
 h[0]+=a;h[1]+=b0;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;
}
static void sha256_digest(const unsigned char *p,size_t n,unsigned char out[32]){
 uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 unsigned char tail[128]={0};size_t blocks=n/64,remain=n%64,i,pad;uint64_t bits=(uint64_t)n*8;
 for(i=0;i<blocks;i++)sha256_block(h,p+i*64);
 memcpy(tail,p+blocks*64,remain);tail[remain]=0x80;pad=remain<56?64:128;
 for(i=0;i<8;i++){tail[pad-1-i]=(unsigned char)(bits>>(8*i));}
 sha256_block(h,tail);if(pad==128)sha256_block(h,tail+64);
 for(i=0;i<8;i++){out[i*4]=h[i]>>24;out[i*4+1]=h[i]>>16;out[i*4+2]=h[i]>>8;out[i*4+3]=h[i];}
}

static int hash_matches(const unsigned char *p,size_t n,const char *expected) {
    unsigned char digest[32];char hex[65];unsigned i;
    sha256_digest(p,n,digest);
    for(i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",digest[i]);
    return strcmp(hex,expected)==0;
}
