// Standalone host experiment; not a runtime dispatch interface.
#include <array>
#include <algorithm>
#include <chrono>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef K80_COMPARE_K05
#include "q1_reference.h"
#endif
namespace lab {
using Byte = std::uint8_t;
constexpr size_t N=128, B=18;
using Mask=std::array<Byte,16>;
struct Plane { Mask mask{}; float alpha=0; };
struct Group { std::array<Plane,3> p{}; unsigned depth=0; };
struct View { const Byte* bytes; size_t size, offset, rows, cols, stride; };
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
float checked(float x){require(std::isfinite(x),"non-finite arithmetic");return x;}
void validate(View v){
    require(v.bytes && v.rows && v.cols && v.cols%N==0,"invalid matrix shape");
    size_t packed=v.cols/N*B;
    require(v.stride>=packed && v.offset<=v.size && packed<=v.size-v.offset,"invalid row extent");
    require(v.rows-1<=(v.size-v.offset-packed)/v.stride,"invalid matrix extent");
}
bool bit(const Mask& m,size_t i){return (m[i/8]>>(i%8))&1;}
float scale(const Byte* b){
    std::uint16_t h; std::memcpy(&h,b,2);
    unsigned e=(h>>10)&31, f=h&1023;
    require(e!=31,"non-finite half scale");
    // Construct exact binary32 bits, including signed zero and subnormals.
    std::uint32_t u=std::uint32_t(h&0x8000)<<16;
    if(e)u|=((e+112)<<23)|(f<<13);
    else if(f){unsigned p=0;while((f&1024)==0){f<<=1;++p;}u|=((113-p)<<23)|((f&1023)<<13);}
    float d;std::memcpy(&d,&u,4);return d;
}
unsigned pop(std::uint64_t x){
#if defined(__GNUC__) || defined(__clang__)
    return unsigned(__builtin_popcountll(x));
#else
    x-= (x>>1)&0x5555555555555555ULL;
    x=(x&0x3333333333333333ULL)+((x>>2)&0x3333333333333333ULL);
    return unsigned((((x+(x>>4))&0x0f0f0f0f0f0f0f0fULL)*0x0101010101010101ULL)>>56);
#endif
}
int dot(const Byte* w,const Mask& m){
    std::uint64_t a,b,c,d;std::memcpy(&a,w,8);std::memcpy(&b,w+8,8);
    std::memcpy(&c,m.data(),8);std::memcpy(&d,m.data()+8,8);
    return 128-2*int(pop(a^c)+pop(b^d));
}
float energy(const std::array<float,N>& r){float s=0;for(float x:r)s=checked(s+checked(x*x));return s;}
Group encode(const float* x,unsigned mode,float t1,float t2){
    require(x && mode>=1 && mode<=4,"invalid encoder input");
    require(std::fegetround()==FE_TONEAREST,"rounding mode");
    require(std::isfinite(t1)&&std::isfinite(t2)&&t1>=0&&t1<=1&&t2>=0&&t2<=1,"invalid thresholds");
    std::array<float,N> r{};bool zero=true;for(size_t i=0;i<N;++i){r[i]=checked(x[i]);zero=zero&&r[i]==0;}
    Group out;float e=0;
    if(mode==4){if(zero)return out;e=energy(r);require(e>0,"energy underflow");}
    unsigned limit=mode==4?3:mode;
    for(unsigned j=0;j<limit;++j){
        auto& p=out.p[j];float s=0;
        for(size_t i=0;i<N;++i){if(r[i]>=0)p.mask[i/8]|=Byte(1u<<(i%8));s=checked(s+std::fabs(r[i]));}
        p.alpha=s/128.0f;
        for(size_t i=0;i<N;++i)r[i]=checked(r[i]-(bit(p.mask,i)?p.alpha:-p.alpha));
        ++out.depth;
        if(mode==4&&j<2&&checked(energy(r)/e)<=(j==0?t1:t2))break;
    }return out;
}
void prepare(const std::vector<float>& x,unsigned mode,float t1,float t2,std::vector<Group>& scratch){
    require(!x.empty()&&x.size()%N==0&&scratch.size()==x.size()/N,"scratch shape");
    for(size_t g=0;g<scratch.size();++g)scratch[g]=encode(x.data()+g*N,mode,t1,t2);
}
void consume(View v,const std::vector<Group>& scratch,std::vector<float>& y){
    validate(v);require(scratch.size()==v.cols/N&&y.size()==v.rows,"consumer shape");
    for(auto& g:scratch){require(g.depth<=3,"bad depth");for(unsigned j=0;j<g.depth;++j)require(std::isfinite(g.p[j].alpha)&&g.p[j].alpha>=0,"bad alpha");}
    for(size_t row=0;row<v.rows;++row){float sum=0;const Byte* b=v.bytes+v.offset+row*v.stride;
        for(const auto& g:scratch){float p=0;float d=scale(b);
            for(unsigned j=0;j<g.depth;++j)p=checked(p+checked(g.p[j].alpha*float(dot(b+2,g.p[j].mask))));
            sum=checked(sum+checked(d*p));b+=B;
        }y[row]=sum;
    }
}
void reference(View v,const std::vector<float>& x,std::vector<float>& y){
    validate(v);require(x.size()==v.cols&&y.size()==v.rows,"reference shape");for(float z:x)checked(z);
    for(size_t row=0;row<v.rows;++row){float sum=0;for(size_t g=0;g<v.cols/N;++g){
        const Byte* b=v.bytes+v.offset+row*v.stride+g*B;float d=scale(b);
        for(size_t i=0;i<N;++i){float w=(b[2+i/8]>>(i%8))&1?d:-d;sum=checked(sum+checked(w*x[g*N+i]));}
    }y[row]=sum;}
}
struct Rng{std::uint32_t s=0x004b3035;std::uint32_t next(){s^=s<<13;s^=s>>17;s^=s<<5;return s;}};
void fill(std::vector<Byte>& w,View v,std::vector<float>& x,Rng& r){
    for(float& z:x)z=float(int(r.next()%8193)-4096)/127;
    const std::uint16_t h[]={0,0x8000,0x3c00,0xbc00,0x3800,0x0001,0x8400,0x3555};
    for(size_t i=0;i<v.rows;++i)for(size_t g=0;g<v.cols/N;++g){Byte* b=w.data()+v.offset+i*v.stride+g*B;auto d=h[r.next()%8];std::memcpy(b,&d,2);for(size_t j=2;j<B;++j)b[j]=Byte(r.next());}
}
void test(){
    Mask m{};std::array<Byte,16>w{};for(unsigned k=0;k<=128;++k){require(dot(w.data(),m)==128-2*int(k),"hamming");if(k<128)w[k/8]|=Byte(1u<<(k%8));}
    std::array<float,N> a{};for(size_t i=3;i<N;i+=4)a[i]=4;
    require(encode(a.data(),4,.75f,.1875f).depth==1,"boundary B1");
    require(encode(a.data(),4,std::nextafter(.75f,0.f),.1875f).depth==2,"boundary B2");
    require(encode(a.data(),4,0,0).depth==3,"boundary B3");
    a.fill(0);require(encode(a.data(),4,0,0).depth==0,"zero adaptive");
    unsigned checks=0;Rng rng;
    for(size_t c=0;c<32;++c){size_t cols=(1+c%3)*N,rows=3,stride=cols/N*B+7;
        std::vector<Byte> bytes(3+rows*stride,0xa5);View v{bytes.data(),bytes.size(),3,rows,cols,stride};
        std::vector<float>x(cols),y(rows),recon(cols),z(rows);std::vector<Group>g(cols/N);fill(bytes,v,x,rng);
        if(c%4==0)std::fill(x.begin(),x.begin()+N,0);
        for(unsigned mode=1;mode<=4;++mode){prepare(x,mode,.25f,.1f,g);consume(v,g,y);
#ifdef K80_COMPARE_K05
            using namespace k80nsai::q1_reference;
            NativeView nv{v.bytes,v.size,v.offset,v.rows,v.cols,v.stride};std::vector<Basis> oracle;
            for(size_t k=0;k<g.size();++k){k80nsai::q1_reference::Group input{};std::copy_n(x.data()+k*N,N,input.data());auto b=mode==4?encode_adaptive(input,.25f,.1f).basis:encode_fixed(input,mode);require(b.computed_depth==g[k].depth&&b.consumed_depth==g[k].depth,"K05 depth");for(unsigned j=0;j<g[k].depth;++j){require(b.planes[j].alpha==g[k].p[j].alpha&&b.planes[j].signs==g[k].p[j].mask,"K05 plane");}oracle.push_back(b);}
            for(size_t i=0;i<rows;++i)require(y[i]==dot_masks(nv,i,oracle),"K05 dot");
#endif
            for(size_t k=0;k<g.size();++k)for(size_t i=0;i<N;++i){float q=0;for(unsigned j=0;j<g[k].depth;++j)q+=bit(g[k].p[j].mask,i)?g[k].p[j].alpha:-g[k].p[j].alpha;recon[k*N+i]=q;}
            reference(v,recon,z);for(size_t i=0;i<rows;++i){double mass=0;for(size_t k=0;k<g.size();++k){double d=std::abs(scale(v.bytes+v.offset+i*v.stride+k*B));for(unsigned j=0;j<g[k].depth;++j)mass+=d*128*g[k].p[j].alpha;}
                auto gamma=[](double n){double u=std::ldexp(1.,-24);return n*u/(1-n*u);};double bound=(gamma(cols+8)+gamma(g.size()+8))*mass+(cols+g.size()+16)*std::numeric_limits<float>::denorm_min();require(std::abs(double(y[i])-z[i])<=bound,"reconstruction bound");++checks;}
        }
    }
    auto rejects=[](auto fn){bool failed=false;try{fn();}catch(const std::runtime_error&){failed=true;}require(failed,"negative control accepted");};
    a[0]=std::numeric_limits<float>::infinity();rejects([&]{encode(a.data(),1,0,0);});a[0]=0;
    rejects([&]{encode(a.data(),4,-1,0);});rejects([&]{encode(a.data(),0,0,0);});
    rejects([&]{validate(View{w.data(),w.size(),0,1,127,18});});
    rejects([&]{validate(View{w.data(),w.size(),0,1,128,18});});
    std::uint16_t inf=0x7c00;Byte b[2];std::memcpy(b,&inf,2);rejects([&]{scale(b);});
    std::cout<<"PASS 129 hamming distances; "<<checks<<" reconstructed row checks; 6 refusals; adaptive boundaries and zero\n";
#ifdef K80_COMPARE_K05
    std::cout<<"PASS K05 exact plane/depth and mask-dot comparison on same 384 rows\n";
#else
    std::cout<<"K05 differential NOT RUN (compile with K80_COMPARE_K05)\n";
#endif
}
void bench(unsigned mode,size_t rows=1024,size_t cols=4096){
    constexpr size_t reps=15;size_t stride=cols/N*B;
    std::vector<Byte>w(rows*stride);View v{w.data(),w.size(),0,rows,cols,stride};
    std::vector<float>x(cols),y(rows),original(rows);std::vector<Group>scratch(cols/N);Rng r;fill(w,v,x,r);
    reference(v,x,original);using Clock=std::chrono::steady_clock;std::vector<double>enc,mat,total;double err=0,norm=0;size_t hist[4]={};
    for(size_t i=0;i<=reps;++i){auto t=Clock::now();if(mode)prepare(x,mode,.25f,.1f,scratch);auto u=Clock::now();if(mode)consume(v,scratch,y);else reference(v,x,y);auto end=Clock::now();if(i){enc.push_back(std::chrono::duration<double,std::micro>(u-t).count());mat.push_back(std::chrono::duration<double,std::micro>(end-u).count());total.push_back(std::chrono::duration<double,std::micro>(end-t).count());}}
    for(size_t i=0;i<rows;++i){double d=double(y[i])-original[i];err+=d*d;norm+=double(original[i])*original[i];}if(mode)for(auto& g:scratch)++hist[g.depth];
    auto median=[](std::vector<double> v){std::sort(v.begin(),v.end());return v[v.size()/2];};
    std::cout<<mode<<','<<rows<<','<<cols<<','<<median(enc)<<','<<median(mat)<<','<<median(total)<<','<<std::sqrt(err/norm)<<','<<hist[0]<<','<<hist[1]<<','<<hist[2]<<','<<hist[3]<<','<<(mode?scratch.size()*sizeof(Group):0)<<'\n';
}
}
int main(int argc,char**argv){try{
    static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559,"binary32 required");
    if(argc==2&&std::string(argv[1])=="test"){lab::test();return 0;}
    if(argc==2&&std::string(argv[1])=="bench"){std::cout<<"mode,rows,cols,encode_us,consume_us,total_us,relative_l2,depth0,depth1,depth2,depth3,scratch_bytes\n";for(unsigned m=0;m<=4;++m)lab::bench(m);return 0;}
    if(argc==2&&std::string(argv[1])=="sweep"){std::cout<<"mode,rows,cols,encode_us,consume_us,total_us,relative_l2,depth0,depth1,depth2,depth3,scratch_bytes\n";for(size_t cols:{128u,1024u,4096u})for(size_t rows:{1u,4u,16u,64u,256u,1024u})for(unsigned m=0;m<=4;++m)lab::bench(m,rows,cols);return 0;}
    std::cerr<<"usage: basis_lab test|bench|sweep (synthetic host only; real model/GPU unavailable)\n";return 2;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
