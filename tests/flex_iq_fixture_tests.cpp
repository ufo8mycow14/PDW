#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>
#include "utils/audio_signal_core.h"
#include "utils/rtl_signal_conditioner.h"
#include "utils/decoder_audio_adapter.h"
#include "utils/flex_fragment_reassembly_core.h"
#include "utils/flex_fragment_integrity.h"
#include "utils/flex_frame_tracking.h"

// Native presentation, timers and unrelated protocol sinks are replaced here.
// CMake extracts acquisition, deinterleaving and BCH bodies from current source.
// These fixtures contain generated codewords only: no radio capture or traffic.
enum { INDEX512, INDEX1200, INDEX2400, INDEX1600, INDEX3200 };
enum { MODE_POCSAG, MODE_P512, MODE_P1200, MODE_P2400, MODE_IDLE,
       STAT_POCSAG512, STAT_POCSAG1200, STAT_POCSAG2400 };
enum { STAT_FLEX1600, STAT_FLEX3200, STAT_FLEX6400 };
enum { MODE_FLEX_A=1, MODE_FLEX_B=2, MODE_FLEX_C=4, MODE_FLEX_D=8, COLOR_MISC=7 };
enum { MODE_SECURE, MODE_SHORT_INSTRUCTION, MODE_SH_TONE, MODE_STNUM,
       MODE_SFNUM, MODE_ALPHA, MODE_BINARY, MODE_NUNUM };
enum { MSG_CAPCODE, MSG_TIME, MSG_DATE, MSG_MODE, MSG_TYPE, MSG_BITRATE };
enum { COLOR_ADDRESS, COLOR_TIMESTAMP, COLOR_MODETYPEBIT, COLOR_BITERRORS,
       COLOR_MESSAGE, COLOR_INSTRUCTIONS, COLOR_NUMERIC };
const int NUM_STAT=8, STAT_ALPHA=0, STAT_NUMERIC=1, FILTER_CAPCODE_LEN=9;
const int DEFAULT_HI_AUDIO=1, DEFAULT_LO_AUDIO=0;
const int SYNC1=0xA6C6, SYNC2=0xAAAA, EOT1=0xAAAA, EOT2=0xFFFF;
const double COURSE_CLKT_HI=2.02, COURSE_CLKT_LO=.18, FINE_CLKT_HI=1.90,
    FINE_CLKT_LO=.32, FINE_CLKT3200_HI=1.92, FINE_CLKT3200_LO=.34;
struct TestProfile {
    bool rtlSignalConditionerEnabled=true;
    bool monitor_mobitex=false, monitor_ermes=false, decodepocsag=true, decodeflex=true;
    bool pocsag_512=true, pocsag_1200=true, pocsag_2400=true, invert=false;
    bool flex_1600=true, flex_3200=true, flex_6400=true, FlexTIME=false;
    bool FlexGroupMode=false, flexFragmentReassemblyEnabled=false, convert_si=false;
    bool shownumeric=true, showtone=true, showinstr=true, showmisc=true;
    int audioThreshold[5]={}, audioResync[5]={}, audioCentering[5]={};
} Profile;
struct PdwSignalDecoderStateGuard {};
struct PdwWindowTitleGuard {};
struct PocsagSink { int lastInput=-2; void frame(int bit) { lastInput=bit; } } pocsag;
struct MobitexStub { int bitrate=1600; } mb;
int au_threshold[10]={0,1,2,5,9,14,17,24,30,44};
int au_offset_center[10]={0,1,-1,2,-2,3,-3,4,-4,5};
char high_audio=1, low_audio=0, atb_bit=0;
int val=0, nSamples=0, preamble_count[3]={}, flex_cnt_1600=0, sync_bit=0;
int crossing=0, pre_threshold=0, atb_value=0, atb_len=0, atb_sig_cnt=0;
int atb_center[5]={}, atb_threshold[5]={}, atb_sample_offset[5]={};
int config_index=INDEX1600, cross_over=0, skipped_sc=0, pocsag_baud_rate=0;
int pocbit=0, flex_timer=0, g_sps2=1600, level=2, process_acars_bit=0;
long atb_ctr=0, BaudRate=1600, last_baud_rate=0;
long double WatchStep=0, clkt_hi=FINE_CLKT_HI, clkt_lo=FINE_CLKT_LO;
double WatchCtr=0, exc=0;
bool bMode_IDLE=false;
std::atomic<int> g_modernCaptureKind{3};
pdw::signal::AdaptiveSlicer g_enhancedAudioSlicer;
pdw::signal::PagingBasebandFilter g_pagingBasebandFilter;
pdw::signal::PagingBasebandFilter g_feedBasebandFilter;
std::uint32_t ActiveAudioSampleRate() { return 44100; }
void UpdateSigInd(int) {}
void display_showmo(int) {}
unsigned int bch[1025]={}, ecs[25]={};
char ob[32]={}, phase='A';
int flex_blk=0, flex_bc=0, flex_speed=STAT_FLEX1600, g_sps=1600;
unsigned short flexSyncWords[4]={};
unsigned int flexSyncBitCount=0;
pdw::flex::FrameContinuity flexContinuity;
int syncs[8]={0x870C,0x7B18,0xB068,0xDEA0,0,0,0,0x4C7C};
bool bFlexActive=false, bReflex=false, bFLEX_Frame_contains_SI=false;
bool bEmpty_Frame=false, bFlexTIME_detected=true, bFlexTIME_not_used=true;
int iCurrentCycle=0, iCurrentFrame=0, Pane1=0;
double rcver[65]={}, ct1600=1, ct3200=1, ct_bit=1;
double rcv_clkt=1, rcv_clkt_hi=1, rcv_clkt_fl=1;
unsigned errorsByCount[4]={}, headers=0;
void CountBiterrors(int errors) { ++errorsByCount[(std::min)(errors,3)]; }
void CountPagingBchWord(int errors) { CountBiterrors(errors); }
void display_color(int*,int) {}
void display_line(int*) {}
void display_show_strV2(int*,char*) {}
#define display_cfstatus ApplyFixtureFrameStatus
#include "flex-status.inc"
#undef display_cfstatus
void display_cfstatus(int cycle,int frame) { if (cycle>=0 && frame>=0) ++headers; ApplyFixtureFrameStatus(cycle,frame); }
bool messageFixture=false, fragmentFixture=false, bFLEX_groupmessage=false;
std::uint64_t fixtureClockMs=1000;
long capcode=0;
int FLEX_9=0, FlexTempAddress=0, iMessageIndex=0;
unsigned long hourly_stat[NUM_STAT][2]={}, hourly_char[NUM_STAT][2]={};
unsigned long daily_stat[NUM_STAT][2]={}, daily_char[NUM_STAT][2]={};
char Current_MSG[9][128]={}, szWindowText[6][1000]={};
char szCurrentDate[40]="01-01-00", szCurrentTime[40]="00:00:00";
char aNumeric[17]="0123456789*U -][";
char vtype[8][9]={"SECURE "," INSTR ","SH/TONE"," StNUM "," SfNUM "," ALPHA ","BINARY "," NuNUM "};
unsigned char message_buffer[4096]={};
BYTE message_color[4096]={}, messageitems_colors[7]={};
std::vector<std::string> displayedMessages, displayedModes;
pdw::flex::FragmentReassembler g_flexFragmentReassembler;
void flex_fragment_reassembly_reset() { g_flexFragmentReassembler.Reset(); }
void multipart_message_reassembly_reset() {}
std::uint64_t FlexFragmentNowMs() { return fixtureClockMs; }
void Get_Date_Time() {}
void display_show_char(int*,int c) { message_buffer[iMessageIndex++]=static_cast<unsigned char>(c); }
void display_show_str(int*,const char* text) { while(*text) display_show_char(&Pane1,*text++); }
void ShowMessage() {
    if (messageFixture) {
        displayedMessages.emplace_back(reinterpret_cast<char*>(message_buffer),iMessageIndex);
        displayedModes.emplace_back(Current_MSG[MSG_MODE]);
    }
    iMessageIndex=0;
}
unsigned incompleteRows=0;
void ShowIncompleteFlexMessage(int) {
    ++incompleteRows;
    if (Current_MSG[MSG_BITRATE][3]!='0') throw std::runtime_error("FLEX position corrupted the radio bitrate");
    ShowMessage();
}
void ShowDeliveredFlex(pdw::flex::FragmentObservation& observation) {
    ShowIncompleteFlexMessage(static_cast<int>(observation.fragmentNumber));
}
void SuppressCurrentMessage() {
    if (!fragmentFixture) throw std::runtime_error("Unexpected suppression in standalone fixture");
    std::memset(message_buffer,0,sizeof(message_buffer));
    iMessageIndex=0;
}
void ShowAssembledFlexCopy(const pdw::flex::FragmentResult& res) {
    if (!fragmentFixture) throw std::runtime_error("Unexpected assembled copy");
    if (!res.text.empty()) {
        displayedMessages.push_back(res.text);
        displayedModes.push_back(res.displayMode);
    }
}
void ConvertGroupcall(long,const char*,long,int) { throw std::runtime_error("Unexpected group call"); }
void AddAssignment(int,int,long) { throw std::runtime_error("Unexpected assignment"); }
void Check4_MissedGroupcalls() {}
struct FLEX {
    char block[256]={}; unsigned char block_rel[256]={}; long frame[200]={};
    unsigned int damagedWords[88]{};
    bool correctedTwice[88]{};
    bool otherWordsClean=false;
    void showwordhex(int) {} void showword(int) {}
    void showframe(int address,int vector,const pdw::flex::AlphaBlockLayout& recovered={}) {
        if(messageFixture) DecodeMessage(address,vector,recovered);
    }
    void DecodeMessage(int,int,const pdw::flex::AlphaBlockLayout&); void FlexTIME() {}
    int xsumchk(long); void show_address(long,long,bool); void show_phase_speed(int);
    void showblock(int);
} phase_A, phase_B, phase_C, phase_D;

#define ecd ProductionEcd
#include "bch.inc"
#undef ecd
using Word = std::array<int,32>;
std::vector<Word> expectedWords;
size_t receivedWords=0;
unsigned rawBitErrors=0, dataBitErrors=0;
bool compareFixture=false;
void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
int ecd() {
    if (!compareFixture) return ProductionEcd();
    Require(receivedWords < expectedWords.size(), "Unexpected decoded word");
    const Word& expected=expectedWords[receivedWords++];
    for (int b=0;b<32;++b) rawBitErrors += ob[b]!=expected[b];
    const int result=ProductionEcd();
    // The production corrector repairs information bits, not parity bits.
    for (int b=0;b<21;++b) dataBitErrors += ob[b]!=expected[b];
    return result;
}
#include "flex.inc"
#define showframe DecodeMessage
#include "flex-message.inc"
#undef showframe
#include "slicer.inc"

Word Codeword(unsigned value) {
    Word bits={}; unsigned ecc=0, parity=0, contribution=0x3B4;
    for (unsigned i=0;i<21;++i) {
        bits[i]=(value>>i)&1;
        if (bits[i]) { ecc^=contribution; parity^=1; }
        contribution=(contribution&1)?((contribution>>1)^0x3B4):(contribution>>1);
    }
    for (unsigned i=0;i<10;++i) { bits[21+i]=(ecc>>(9-i))&1; parity^=bits[21+i]; }
    bits[31]=parity;
    return bits;
}
void CheckBch() {
    setupecc(); compareFixture=false;
    for (unsigned value : {0u,1u,0x13579u,0x155555u,0x1fffffu}) {
        const Word expected=Codeword(value);
        // Every single-bit and two-bit error location, including parity.
        for (int first=-1;first<32;++first) for (int second=first;second<32;++second) {
            if (first==-1 && second!=-1) continue;
            for (int b=0;b<32;++b) ob[b]=static_cast<char>(expected[b]);
            if (first>=0) ob[first]^=1;
            if (second>first) ob[second]^=1;
            const int errorCount=ProductionEcd();
            if (errorCount!=(first<0?0:second==first?1:2))
                std::cerr<<"Synthetic BCH value="<<value<<" positions="<<first<<','<<second
                    <<" reported="<<errorCount<<std::endl;
            Require(errorCount==(first<0?0:second==first?1:2), "BCH error count mismatch");
            for (int b=0;b<21;++b) Require(ob[b]==expected[b], "BCH data recovery failed");
        }
        for (int a=0;a<32;++a) for (int b=a+1;b<32;++b) for (int c=b+1;c<32;++c) {
            for (int bit=0;bit<32;++bit) ob[bit]=static_cast<char>(expected[bit]);
            ob[a]^=1; ob[b]^=1; ob[c]^=1;
            Require(ProductionEcd()==3, "Three-bit error accepted as correctable");
        }
        // Reliability-gated Chase-ML recovers 3-bit and 4-bit simulcast-null erasures
        // while rejecting high-confidence non-erased errors.
        {
            std::uint8_t rel[32];
            std::fill(std::begin(rel), std::end(rel), static_cast<std::uint8_t>(170));
            for (int bit=0;bit<32;++bit) ob[bit]=static_cast<char>(expected[bit]);
            ob[2]^=1; ob[10]^=1; ob[18]^=1;
            rel[2]=12; rel[10]=18; rel[18]=22;
            pdw::signal::StageCodewordReliability(rel);
            Require(ProductionEcd()==2, "Chase-ML must recover 3-bit simulcast-null erasure");
            for (int b=0;b<21;++b) Require(ob[b]==expected[b], "Chase-ML 3-bit data recovery failed");

            std::fill(std::begin(rel), std::end(rel), static_cast<std::uint8_t>(170));
            for (int bit=0;bit<32;++bit) ob[bit]=static_cast<char>(expected[bit]);
            ob[1]^=1; ob[9]^=1; ob[17]^=1; ob[25]^=1;
            rel[1]=8; rel[9]=14; rel[17]=19; rel[25]=24;
            pdw::signal::StageCodewordReliability(rel);
            Require(ProductionEcd()==2, "Chase-ML must recover 4-bit simulcast-null erasure");
            for (int b=0;b<21;++b) Require(ob[b]==expected[b], "Chase-ML 4-bit data recovery failed");
        }
    }
    // Motorola 555555AA unused-block idle pattern must never false-accept under Chase-ML.
    {
        std::uint8_t rel[32];
        for (int j=0;j<32;++j) {
            ob[j]=static_cast<char>((j<24)?(j&1):((j+1)&1));
            rel[j]=170;
        }
        pdw::signal::StageCodewordReliability(rel);
        Require(ProductionEcd()==3, "Motorola 555555AA idle pattern must not false-accept");
    }
}
std::string FixtureText(int p) { return std::string("SYNTHETIC PAGER ")+char('A'+p)+": 12345"; }
unsigned WithChecksum(unsigned word) {
    unsigned sum=0;
    for (unsigned shift=4;shift<=20;shift+=4) sum+=(word>>shift)&15;
    return (word&~15u)|((15-sum)&15u);
}
bool nativeSplitFixture=false;
bool mixedPageFixture=false;
bool signatureFixture=false;
std::array<unsigned,88> MessageFrame(int phaseIndex,bool reused=false) {
    std::array<unsigned,88> frame; frame.fill(0x155555);
    frame[0]=WithChecksum(2u<<10);
    frame[1]=32768+123456+(reused?0:nativeSplitFixture?phaseIndex/2:phaseIndex);
    const char* splitParts[]={reused?"Part: [1/2] SYNTHETIC ":"SYNTHETIC FLEX ",reused?"TEXT":"COMPLETE",
        "(Part2of2) COMPLETE","Part: [1/2] SYNTHETIC TEXT"};
    if (mixedPageFixture) {
        if (phaseIndex==2) frame[1]=32768+123456;
        splitParts[0]="[1 of 2 parts] SYNTHETIC ";
        splitParts[1]="TEXT";
        splitParts[2]="[2 of 2 parts] COMPLETE";
        splitParts[3]="WAITING";
    }
    const std::string text=nativeSplitFixture?std::string(splitParts[phaseIndex]):FixtureText(phaseIndex);
    const bool continuation=nativeSplitFixture && phaseIndex==1;
    frame[3]=continuation?0u:(3u<<11);
    if (nativeSplitFixture && phaseIndex<2) frame[3]|=(17u<<13)|(phaseIndex==0?1u<<10:0u);
    if (mixedPageFixture && phaseIndex==3) frame[3]|=(18u<<13)|(1u<<10);
    size_t position=0;
    unsigned word=4;
    while (position<text.size()) {
        frame[word]=0;
        const int start=word==4 && !continuation?7:0;
        for (int shift=start;shift<=14;shift+=7)
            frame[word]|=static_cast<unsigned>(position<text.size()?text[position++]:3)<<shift;
        ++word;
    }
    frame[2]=WithChecksum((MODE_ALPHA<<4)|(3u<<7)|((word-3)<<14));
    if (signatureFixture && !continuation) {
        const std::string whole=phaseIndex?text:text+splitParts[1];
        unsigned signature=127;
        for (unsigned char character:whole) signature-=character;
        frame[4]|=signature&127u;
    }
    unsigned check=1023;
    for (unsigned index=3;index<word;++index) {
        for (unsigned octet=0;octet<3;++octet) check-=(frame[index]>>(octet*8))&255u;
    }
    frame[3]|=check&1023u;
    return frame;
}
std::vector<int> Symbols(bool four, bool fast, bool timed, int firstPhase=0) {
    expectedWords.clear(); std::vector<int> symbols;
    auto bit=[&](int b) { symbols.push_back(b?0:3); };
    for (unsigned i=0;i<256;++i) bit(i&1);
    const unsigned header=syncs[(four?2:0)+(fast?1:0)];
    for (unsigned word : {header,0xA6C6u,0xAAAAu,header^0xffffu})
        for (int b=15;b>=0;--b) bit((word>>b)&1);
    for (unsigned i=0;i<16;++i) bit(i&1);
    const Word fiw=Codeword(0x13579); expectedWords.push_back(fiw);
    for (int b:fiw) bit(b);
    // 25 ms Sync-2 timing at the payload symbol rate. Direct-symbol tests
    // use the 40-call holdoff expected by frame_flex; audio tests use 80 at
    // 3200 sps. Alternation is a timing fixture, not a complete Sync-2 code.
    for (unsigned i=0;i<(fast&&timed?80u:40u);++i) bit(i&1);
    std::mt19937 random(554);
    for (int block=0;block<11;++block) {
        Word words[4][8]={};
        for (int p=0;p<4;++p) {
            if ((p%2 && !four) || (p>=2 && !fast)) continue;
            const auto message=MessageFrame(firstPhase+p);
            for (int w=0;w<8;++w) {
                words[p][w]=Codeword(messageFixture?(message[block*8+w]^0x1fffff):
                    ((random()&0x1fffff)|0x100));
                expectedWords.push_back(words[p][w]);
            }
        }
        for (int b=0;b<32;++b) for (int w=0;w<8;++w) for (int p=0;p<(fast?4:2);p+=2) {
            const int a=words[p][w][b], outer=words[p+1][w][b];
            symbols.push_back(four?(a?(outer?0:1):(outer?3:2)):(a?0:3));
        }
    }
    for (unsigned i=0;i<128;++i) bit(i&1);
    return symbols;
}
void ResetFixture(int preset) {
    Profile=TestProfile(); Profile.invert=true; Profile.audioThreshold[INDEX1600]=2;
    high_audio=0; low_audio=1; sync_bit=1; crossing=atb_len=pocbit=flex_timer=0;
    level=2; g_sps=g_sps2=1600; flex_blk=flex_bc=0;
    bReflex=bFlexActive=false; flex_speed=STAT_FLEX1600;
    phase_A=FLEX(); phase_B=FLEX(); phase_C=FLEX(); phase_D=FLEX();
    displayedMessages.clear(); displayedModes.clear(); iMessageIndex=0;
    incompleteRows=0;
    std::memset(errorsByCount,0,sizeof(errorsByCount));
    headers=rawBitErrors=dataBitErrors=0; receivedWords=0; compareFixture=true;
    setupecc(); SetAudioConfig(preset); flex_reset(); Reset_ATB();
    g_feedBasebandFilter.Reset();
}
void CheckResult(bool requireClean) {
    if (dataBitErrors || rawBitErrors || receivedWords!=expectedWords.size())
        std::cerr<<"Synthetic words="<<receivedWords<<'/'<<expectedWords.size()
            <<" raw errors="<<rawBitErrors<<" data errors="<<dataBitErrors
            <<" error buckets="<<errorsByCount[0]<<'/'<<errorsByCount[1]<<'/'
            <<errorsByCount[2]<<'/'<<errorsByCount[3]<<std::endl;
    Require(headers==1, "Frame header lost or duplicated");
    Require(receivedWords==expectedWords.size(), "Decoded word count mismatch");
    Require(dataBitErrors==0, "Recovered data or phase differs from transmitted fixture");
    Require(errorsByCount[3]==0, "Uncorrectable fixture word");
    if (requireClean) Require(rawBitErrors==0, "Clean IQ required error correction");
}
unsigned char Quantize(double value) {
    return static_cast<unsigned char>((std::max)(0,(std::min)(255,
        static_cast<int>(std::floor(127.5+128*value+.5)))));
}
std::vector<unsigned char> Modulate(const std::vector<int>& symbols,bool four,bool fast,int scenario) {
    std::mt19937 random(555);
    std::uniform_real_distribution<double> edgeJitter(-0.35,0.35);
    std::normal_distribution<double> noise(0,scenario==1?.01:scenario==10?.12:scenario==12?.03:.000001);
    const double offset=scenario==2?150:scenario==3?-150:scenario==11?((four&&fast)?-2200:-3000):scenario==12?900:0;
    const double ppm=scenario==4?50:scenario==5?-50:scenario==11?-550:0;
    const double amplitude=scenario==6?.06:.2;
    const double adjacentAmp=scenario==12?.35:0.0;
    const double deviation[]={4500,1500,-1500,-4500};
    std::vector<unsigned char> iq; double angle=0, adjAngle=0, nextSample=0;
    iq.reserve(symbols.size() * 1282);
    for (size_t s=0;s<symbols.size();++s) {
        nextSample+=(fast&&s>=368?320:640)*(1+ppm*1e-6);
        // Independently displace payload edges while retaining the symbol
        // centres. A clock that jumps to every edge can skip a short symbol.
        const double boundary=nextSample+(scenario==9 && s>410?
            edgeJitter(random)*(fast?320:640):0);
        while (iq.size()/2<static_cast<size_t>(boundary)) {
            angle+=2*3.14159265358979323846*
                ((scenario==7?-1:1)*deviation[symbols[s]]+offset)/1024000;
            double inPhase=amplitude*std::cos(angle), quadrature=amplitude*std::sin(angle);
            if (adjacentAmp!=0.0) {
                adjAngle+=2*3.14159265358979323846*(12500.0+1200.0*std::sin(iq.size()*0.003))/1024000;
                inPhase+=adjacentAmp*std::cos(adjAngle);
                quadrature+=adjacentAmp*std::sin(adjAngle);
            }
            iq.push_back(Quantize(inPhase+noise(random)));
            iq.push_back(Quantize(quadrature+noise(random)));
        }
    }
    return iq;
}
std::vector<unsigned char> Iq(bool four,bool fast,int scenario) {
    return Modulate(Symbols(four,fast,true),four,fast,scenario);
}
void Feed(const std::vector<float>& audio) {
    // Mirror the production enhanced-RTL feed: band-limit the reference-
    // rate discriminator stream before the legacy 8-bit conversion.
    std::vector<float> filtered(audio);
    g_feedBasebandFilter.Process(filtered.data(), filtered.size());
    std::vector<char> pcm(filtered.size());
    for (size_t i=0;i<filtered.size();++i) {
        const int v=(std::max)(0,(std::min)(255,static_cast<int>(filtered[i]*128+128)));
        pcm[i]=static_cast<char>(static_cast<unsigned char>(v));
    }
    if (!pcm.empty()) Audio_To_Bits(pcm.data(),static_cast<long>(pcm.size()));
}
void Replay(const std::vector<unsigned char>& iq,int preset,size_t chunk,unsigned bandwidth=12500,unsigned audioRate=48000) {
    ResetFixture(preset);
    if (fragmentFixture) {
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
    }
    pdw::signal::RtlSignalConditioner conditioner(1024000,audioRate,bandwidth);
    pdw::signal::DecoderAudioAdapter adapter;
    std::vector<float> audio,reference;
    size_t serviceSamples=0;
    for (size_t start=0;start<iq.size();start+=chunk) {
        conditioner.ProcessUnsignedIq(iq.data()+start,(std::min)(chunk,iq.size()-start),audio);
        if (audio.empty()) continue;
        bool reset=false; adapter.Process(audio.data(),audio.size(),audioRate,false,reference,reset);
        if (reset) Reset_ATB();
        Feed(reference);
        serviceSamples+=audio.size();
        while (serviceSamples>=audioRate/10) {
            serviceSamples-=audioRate/10;
            if (flex_timer && !--flex_timer && !pocbit) { BaudRate=1600; config_index=INDEX1600; }
        }
    }
    if (!fragmentFixture) CheckResult(true);
}
void CheckRejectedSync() {
    // The invariant centre of a FLEX sync is insufficient by itself. Noise
    // or a different signal can match it without either valid outer word.
    // Follow that partial match with a complete synthetic message to prove
    // the decoder does not enter a frame on a rejected header.
    messageFixture=true;
    for (int rejected=0;rejected<4;++rejected) {
        auto symbols=Symbols(false,false,false);
        if (rejected==0) for (int bit=0;bit<16;++bit) symbols[256+bit]=3;
        if (rejected==1) for (int bit=0;bit<16;++bit) {
            const bool value=(0x1234u>>(15-bit))&1u;
            symbols[256+bit]=value?0:3;
            symbols[304+bit]=value?3:0;
        }
        if (rejected==3) for (int offset:{1,18,49}) symbols[256+offset]^=3;
        ResetFixture(5); compareFixture=false;
        if (rejected==2) Profile.flex_1600=false;
        for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
        Require(headers==0, "Rejected FLEX sync started frame processing");
        Require(displayedMessages.empty(), "Rejected FLEX sync produced a message");
        Require(errorsByCount[0]+errorsByCount[1]+errorsByCount[2]+errorsByCount[3]==0,
            "Rejected FLEX sync polluted decoder error counters");
    }
    for (const auto& errors:std::array<std::array<int,2>,3>{{{{18,28}},{{1,61}},{{0,11}}}}) {
        auto symbols=Symbols(false,false,false);
        for (int offset:errors) symbols[256+offset]^=3;
        ResetFixture(5); compareFixture=false;
        for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
        Require(displayedMessages.size()==1 && displayedMessages[0]==FixtureText(0),
            "A two-bit error in one half of a known FLEX sync must not lose the frame");
    }
    messageFixture=false;
}
std::vector<int> AdjacentFrame(int part, unsigned cycle, unsigned frame, int damage, int shift=0, bool badInfo=false) {
    auto symbols=Symbols(false,false,false,part);
    const auto info=Codeword(WithChecksum((cycle<<4)|(frame<<8))^0x1fffffu);
    for (size_t index=0;index<info.size();++index) symbols[336+index]=info[index]?0:3;
    if (badInfo) symbols[367]^=3;
    const int errors[]={1,18,49,29,36,58,60};
    Require(damage>=0 && damage<=7 && shift>=-16 && shift<=16,"Invalid synthetic sync distortion");
    for (int index=0;index<damage;++index) symbols[256+errors[index]]^=3;
    return std::vector<int>(symbols.begin()+(part?224-shift:0),symbols.end()-128);
}
void DamageCodeword(std::vector<int>& symbols,size_t sync,unsigned word) {
    const size_t offset=sync+152+256*(word/8)+(word%8);
    for (unsigned bit:{1u,10u,14u}) symbols.at(offset+8*bit)^=3;
}
void DamageBlockLayout(std::vector<int>& symbols,size_t sync,std::array<unsigned,3> bits) {
    for (const auto bit:bits) symbols.at(sync+152+8*bit)^=3;
}
void CheckSharedBlockDelivery() {
    messageFixture=fragmentFixture=nativeSplitFixture=true;
    const std::array<unsigned,3> shared={0,1,5}, overlap={2,9,28};
    const std::array<unsigned,3> headerConflict={10,5,19}, bodyConflict={25,1,23};
    const std::array<unsigned,3> conflicting={0,1,4}, empty={0,7,8}, zero={0,4,11}, late={12,14,15};
    for (const auto& candidate:{shared,overlap,headerConflict,bodyConflict}) for (unsigned variant=0;variant<12;++variant) {
        const bool competing=candidate==headerConflict || candidate==bodyConflict;
        if (!competing && variant>=9) continue;
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        Profile.FlexGroupMode=variant==8;
        bool inferredOrdinal=false;
        for (int part=0;part<(variant<2?2:1);++part) {
            auto symbols=AdjacentFrame(part,3,20+part,0);
            const bool damaged=part==(variant==1?1:0);
            if (damaged) {
                auto bits=candidate;
                if (variant==2) bits=candidate==shared?conflicting:zero;
                if (variant==3) bits=candidate==shared?empty:late;
                DamageBlockLayout(symbols,part?32:256,bits);
            }
            if (variant==4) symbols[256+111]^=3;
            if (variant>=5 && variant<=7) DamageCodeword(symbols,256,variant==7?4:variant-4);
            if (variant==9) symbols.at(256+152+1+8*19)^=3;
            if (variant==10) symbols.at(256+152+10*256+7+8*31)^=3;
            if (variant==11) symbols.at(256+152+6+8*4)^=3;
            for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
            if (damaged) {
                Require(phase_A.frame[0]>0x3fffffL,"An agreed layout must not invent a header");
                inferredOrdinal=flexContinuity.VerifiedOrdinal()>=0;
            }
        }
        if (variant<2) {
            Require(displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" &&
                !incompleteRows && !g_flexFragmentReassembler.ActiveCount(),
                competing?"A rival pointing at a checksum-invalid vector blocked the verified FLEX pair":
                    candidate==shared?"Agreed header boundaries did not join the verified FLEX pair":
                    "An overlapping control field blocked a verified FLEX pair");
            Require(!inferredOrdinal,"An agreed layout must not authorise a reused message number");
        } else Require(displayedMessages.empty() && !g_flexFragmentReassembler.ActiveCount(),
            "Conflicting boundaries or further damage authorised a layout-only recovery");
    }
    messageFixture=fragmentFixture=nativeSplitFixture=false;
}
void CheckEveryTriple() {
    using pdw::flex::CheckAlphaFragment;
    using pdw::flex::CheckResult;
    ResetFixture(5);
    const auto original=MessageFrame(0);
    Profile.flexFragmentReassemblyEnabled=true;
    const int last=2+static_cast<int>(original[2]>>14);
    unsigned damaged[88]{};
    long words[200]{};
    std::copy(original.begin(),original.end(),words);
    const auto inspect=[&]() {return CheckAlphaFragment(words,damaged,3,4,last,ecs);};
    Require(inspect().result==CheckResult::Matched,"Clean alpha fragment failed the K check");
    words[last]^=1;
    Require(inspect().result==CheckResult::Failed,"K did not include the final padded word");
    words[last]^=1;
    for (int position:{3,4}) {
        const auto code=Codeword(original[position]^0x1fffffu);
        unsigned raw=0;
        for (unsigned bit=0;bit<32;++bit) raw|=static_cast<unsigned>(code[bit])<<bit;
        unsigned exact=0,ambiguous=0;
        words[position]|=0x400000L;
        for (unsigned low=0;low<30;++low) for (unsigned middle=low+1;middle<31;++middle)
        for (unsigned high=middle+1;high<32;++high) {
            damaged[position]=raw^(1u<<low)^(1u<<middle)^(1u<<high);
            const auto check=inspect();
            if (check.result==CheckResult::Ambiguous) {
                ++ambiguous;
                Require(check.position<0 && check.Read(words,position)==words[position],"Ambiguous repair leaked a candidate");
                std::copy(original.begin(),original.end(),phase_A.frame);
                phase_A.frame[position]=0x400000L|((~damaged[position])&0x1fffffu);
                phase_A.damagedWords[position]=damaged[position];
                const unsigned before=incompleteRows;
                phase_A.showframe(1,2);
                Require(incompleteRows==before+1 && !g_flexFragmentReassembler.ActiveCount(),
                    "Ambiguous damage must stay incomplete and out of the join queue");
            } else {
                Require(check.result==CheckResult::Repaired && check.position==position &&
                    check.Read(words,position)==static_cast<long>(original[position]),"Triple-bit repair changed the original");
                ++exact;
            }
        }
        std::cout<<(position==3?"Header: ":"Text: ")<<exact<<" exact, "<<ambiguous<<" ambiguous, 0 incorrect repairs"<<std::endl;
        Require(exact+ambiguous==4960 && exact==(position==3?4900u:4821u),"Triple-bit recovery coverage changed");
        damaged[position]=raw^15u;
        Require(inspect().result==CheckResult::Failed,"Even-parity damage must not trigger triple-bit recovery");
        damaged[position]=raw^7u;
        words[last]|=0x400000L;
        Require(inspect().result==CheckResult::Failed,"Two damaged words must not be guessed");
        words[last]=original[last];
        words[position]=original[position];
    }
    std::copy(words+4,words+last+1,words+87-(last-4));
    Require(CheckAlphaFragment(words,damaged,3,87-(last-4),87,ecs).result==CheckResult::Matched,
        "A long-address header must not include unrelated intervening words");
    for (const auto& bounds:std::vector<std::array<int,3>>{{-1,4,5},{4,4,5},{3,5,4},{3,4,88}}) {
        Require(CheckAlphaFragment(words,damaged,bounds[0],bounds[1],bounds[2],ecs).result==CheckResult::Unchecked,
            "Invalid vector extents reached the repair routine");
    }
}
void CheckPairedDamage() {
    using pdw::flex::CheckAlphaFragment;
    using pdw::flex::CheckResult;
    ResetFixture(5);
    Profile.flexFragmentReassemblyEnabled=true;
    std::mt19937 random(160032);
    std::array<unsigned,32> bits{};
    for (unsigned index=0;index<bits.size();++index) bits[index]=index;
    unsigned exact=0, ambiguous=0;
    for (unsigned trial=0;trial<4096;++trial) {
        const auto original=MessageFrame(trial%2);
        const int last=2+static_cast<int>(original[2]>>14);
        const int firstBad=trial%4<2?3:4;
        const int secondBad=trial%8<4?firstBad+1:last;
        std::copy(original.begin(),original.end(),phase_A.frame);
        for (int position:{firstBad,secondBad}) {
            const auto code=Codeword(original[position]^0x1fffffu);
            unsigned raw=0;
            for (unsigned bit=0;bit<32;++bit) raw|=static_cast<unsigned>(code[bit])<<bit;
            std::shuffle(bits.begin(),bits.end(),random);
            raw^=(1u<<bits[0])|(1u<<bits[1])|(1u<<bits[2]);
            phase_A.damagedWords[position]=raw;
            phase_A.frame[position]=0x400000L|((~raw)&0x1fffffu);
        }
        const auto check=CheckAlphaFragment(phase_A.frame,phase_A.damagedWords,3,4,last,ecs);
        if (check.result==CheckResult::Ambiguous) {
            ++ambiguous;
            for (int index:{firstBad,secondBad}) Require(check.Read(phase_A.frame,index)==phase_A.frame[index],
                "Ambiguous joint repair exposed part of a candidate");
            const unsigned before=incompleteRows;
            phase_A.showframe(1,2);
            Require(incompleteRows==before+1 && !g_flexFragmentReassembler.ActiveCount(),
                "Uncertain paired correction must not enter a join queue");
        } else {
            Require(check.result==CheckResult::Repaired,"Two three-bit errors lost a recoverable fragment");
            for (int index=3;index<=last;++index) Require(check.Read(phase_A.frame,index)==static_cast<long>(original[index]),
                "A joint repair changed the original fragment");
            ++exact;
        }
    }
    std::cout<<"Paired damage: "<<exact<<" exact, "<<ambiguous<<" ambiguous, 0 incorrect repairs"<<std::endl;
    Require(exact>=3500 && ambiguous>0,"Joint correction coverage or ambiguity control regressed");
    for (int extra:{0,1}) {
        ResetFixture(5);
        Profile.flexFragmentReassemblyEnabled=true;
        const auto original=MessageFrame(0);
        std::copy(original.begin(),original.end(),phase_A.frame);
        for (int index=4;index<=5+extra;++index) phase_A.frame[index]|=0x400000L;
        phase_A.showframe(1,2);
        Require(incompleteRows==1 && !g_flexFragmentReassembler.ActiveCount(),
            "Unrecoverable payload damage must not be presented as a good joined row");
    }
}
void CheckInvalidAlphaExtents() {
    for (const bool longAddress:{false,true}) for (const bool continued:{false,true}) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        const int vector=longAddress?3:2;
        const int header=longAddress?4:86;
        const unsigned body=longAddress?87u:86u;
        phase_A.frame[0]=WithChecksum(static_cast<unsigned>(vector)<<10);
        phase_A.frame[1]=longAddress?123:32768+123456;
        if (longAddress) phase_A.frame[2]=0x1ffffe;
        phase_A.frame[vector]=WithChecksum((MODE_ALPHA<<4)|(body<<7)|(3u<<14));
        phase_A.frame[header]=(3u<<11)|(continued?1u<<10:0u);
        phase_A.frame[87]=('O'<<7)|('K'<<14);
        phase_A.showframe(1,vector);
        Require(displayedMessages.size()==1 && displayedMessages.front()=="OK" && incompleteRows==1 &&
            !g_flexFragmentReassembler.ActiveCount(),"Text clipped at the frame boundary must bypass both join queues");
        phase_A.frame[vector]=WithChecksum((MODE_ALPHA<<4)|(static_cast<unsigned>(vector)<<7)|(3u<<14));
        phase_A.showframe(1,vector);
        Require(displayedMessages.size()==1 && !g_flexFragmentReassembler.ActiveCount(),
            "A vector pointing into its own control area must not emit text or hold a fragment");
    }
}
void CheckDamagedBlockHeader() {
    ResetFixture(5);
    const auto original=MessageFrame(0);
    std::copy(original.begin(),original.end(),phase_A.frame);
    const auto header=Codeword(original[0]^0x1fffffu);
    unsigned raw=0, recovered=0, shared=0;
    for (unsigned bit=0;bit<32;++bit) raw|=static_cast<unsigned>(header[bit])<<bit;
    for (unsigned low=0;low<30;++low) for (unsigned middle=low+1;middle<31;++middle)
    for (unsigned high=middle+1;high<32;++high) {
        phase_A.damagedWords[0]=raw^(1u<<low)^(1u<<middle)^(1u<<high);
        phase_A.frame[0]=0x400000L|((~phase_A.damagedWords[0])&0x1fffffu);
        const auto candidate=pdw::flex::RecoverAlphaBlock(phase_A.frame,phase_A.damagedWords,ecs,MODE_ALPHA);
        if (!candidate.Valid()) continue;
        Require(candidate.addressStart==1 && candidate.vectorStart==2,"Recovery selected a different block layout");
        if (candidate.LayoutOnly()) ++shared;
        else {
            Require(candidate.control==static_cast<long>(original[0]),"Recovery invented header bits");
            ++recovered;
        }
    }
    std::cout<<"Block header: "<<recovered<<" exact, "<<shared<<" layout only, "<<4960-recovered-shared
        <<" withheld, 0 incorrect layouts"<<std::endl;
    Require(recovered==4008 && shared==194,"Block layout recovery coverage changed");
    for (int variant=0;variant<9;++variant) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        const int damagedPart=variant==1?1:0;
        for (int part=0;part<2;++part) {
            if (variant>=2 && part) break;
            auto symbols=AdjacentFrame(part,3,20+part,0);
            const size_t sync=part?32:256;
            if (part==damagedPart) DamageCodeword(symbols,sync,0);
            if (variant==2) symbols[sync+111]^=3;
            if (variant==3) DamageCodeword(symbols,sync,1);
            if (variant==4) DamageCodeword(symbols,sync,2);
            if (variant==5) DamageCodeword(symbols,sync,4);
            if (variant==6) Profile.FlexGroupMode=true;
            if (variant==7 || variant==8) {
                auto words=MessageFrame(part);
                const unsigned position=variant==7?2u:4u;
                words[position]=variant==7?WithChecksum((MODE_ALPHA<<4)|(87u<<7)|(3u<<14)):words[position]^1u;
                const auto code=Codeword(words[position]^0x1fffffu);
                for (unsigned bit=0;bit<32;++bit) symbols[sync+152+position+8*bit]=code[bit]?0:3;
            }
            for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
        }
        if (variant<2) {
            Require(displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" &&
                !g_flexFragmentReassembler.ActiveCount(),"A damaged block header dropped a verified FLEX fragment");
        } else Require(displayedMessages.empty() && !g_flexFragmentReassembler.ActiveCount(),
            "Unverified frame, address, vector, group, extent or payload admitted a block repair");
    }
}
unsigned RawCodeword(unsigned word) {
    const auto bits=Codeword(word^0x1fffffu);
    unsigned raw=0;
    for (unsigned bit=0;bit<32;++bit) raw|=static_cast<unsigned>(bits[bit])<<bit;
    return raw;
}
void CheckBlockLayoutOrder() {
    using pdw::flex::ResolveAlphaLayout;
    const unsigned valid=WithChecksum(2u<<10);
    const unsigned overlap=WithChecksum((2u<<8)|(2u<<10));
    pdw::flex::TripleCandidates choices;
    Require(!ResolveAlphaLayout(choices).Valid(),"Empty candidate list supplied a layout");
    choices.count=1;
    choices.words[0]=overlap;
    Require(!ResolveAlphaLayout(choices).Valid(),"A vector started inside its own control field");
    choices.count=2;
    choices.words[1]=valid;
    for (int order=0;order<2;++order) {
        const auto layout=ResolveAlphaLayout(choices);
        Require(layout.LayoutOnly() && layout.addressStart==1 && layout.vectorStart==2,
            "Eliminating overlap must not restore an uncertain control word");
        choices.count=3;
        for (unsigned alternate:{0u,1u,3u,62u}) {
            choices.words[2]=WithChecksum(alternate<<10);
            Require(!ResolveAlphaLayout(choices).Valid(),"A second layout lost its veto after overlap");
        }
        choices.count=2;
        std::swap(choices.words[0],choices.words[1]);
    }
    choices.count=pdw::flex::TripleCandidates::capacity+1;
    Require(!ResolveAlphaLayout(choices).Valid(),"Oversized candidate list accepted");
}
void CheckCompetingVectors() {
    using pdw::flex::ResolveSingleAlphaLayout;
    pdw::flex::TripleCandidates choices;
    choices.count=2;
    choices.words[0]=WithChecksum(2u<<10);
    choices.words[1]=WithChecksum(3u<<10);
    long frame[200]={};
    frame[2]=WithChecksum((MODE_ALPHA<<4)|(3u<<7)|(4u<<14));
    frame[3]=1;
    for (int order=0;order<2;++order) {
        const auto selected=ResolveSingleAlphaLayout(choices,frame);
        Require(selected.LayoutOnly() && selected.addressStart==1 && selected.vectorStart==2,
            "A clean contradictory first vector should exclude only that layout");
        for (long uncertain:{0L,0x1fffffL,0x400001L,static_cast<long>(WithChecksum(0))}) {
            frame[3]=uncertain;
            Require(!ResolveSingleAlphaLayout(choices,frame).Valid(),"An idle, damaged or valid rival must retain its veto");
        }
        frame[3]=1;
        choices.count=3;
        frame[4]=WithChecksum(0);
        frame[7]=1;
        for (unsigned rival:{0u,1u<<10,4u<<10,7u<<10,(1u<<8)|(3u<<10)}) {
            choices.words[2]=WithChecksum(rival);
            Require(!ResolveSingleAlphaLayout(choices,frame).Valid(),
                "Zero, empty, valid, out-of-body or different-address rival lost its veto");
        }
        choices.count=2;
        std::swap(choices.words[0],choices.words[1]);
    }
    choices.count=1;
    choices.words[0]=WithChecksum(3u<<10);
    Require(!ResolveSingleAlphaLayout(choices,frame).Valid(),"Cannot invent a single-address candidate");
    choices.count=pdw::flex::TripleCandidates::capacity+1;
    Require(!ResolveSingleAlphaLayout(choices,frame).Valid(),"An oversized list is not complete evidence");
}
void CheckSignedAddressBoundary() {
    ResetFixture(5);
    messageFixture=signatureFixture=true;
    const auto original=MessageFrame(2);
    const int length=static_cast<int>(original[2]>>14);
    const unsigned raw=RawCodeword(original[0]);
    for (int variant=0;variant<12;++variant) {
        long frame[200]={};
        unsigned damaged[88]={};
        std::copy(original.begin(),original.end(),frame);
        damaged[0]=raw^0x13u;
        frame[0]=0x400000L|((~damaged[0])&0x1fffffu);
        if (variant==1) frame[1]=WithChecksum(original[1]);
        if (variant==2) frame[1]=0x8000;
        if (variant==3) frame[4]^=1;
        if (variant==4) frame[4]&=~127L;
        if (variant==5) frame[3]|=1024;
        if (variant==6) frame[3]&=~(3L<<11);
        if (variant==7) frame[2]=WithChecksum((MODE_ALPHA<<4)|(87u<<7)|(2u<<14));
        if (variant==8) frame[2]^=1;
        if (variant==9) frame[3]^=1;
        if (variant==10) frame[1]|=0x400000;
        if (variant>=3 && variant<=6) {
            frame[3]&=~1023L;
            unsigned sum=1023;
            for (int index=3;index<3+length;++index)
                for (unsigned shift:{0u,8u,16u}) sum-=(frame[index]>>shift)&255u;
            frame[3]|=sum&1023u;
        }
        const auto layout=pdw::flex::RecoverAlphaBlock(frame,damaged,ecs,MODE_ALPHA,variant!=11);
        if (!variant) Require(layout.LayoutOnly() && layout.addressStart==1 && layout.vectorStart==2,
            "A verified standalone message was lost to an invalid extra control word");
        else Require(!layout.Valid(),"Insufficient checksum or address evidence admitted a disputed layout");
    }
    for (int variant=0;variant<6;++variant) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        Profile.FlexGroupMode=variant==3;
        auto symbols=AdjacentFrame(2,3,20,0);
        const std::array<unsigned,3> later={0,1,4},emptyLater={0,7,8},zero={0,4,11};
        DamageBlockLayout(symbols,32,variant==1?emptyLater:variant==2?zero:later);
        if (variant==4) symbols.at(32+152+10*256+7+8*31)^=3;
        if (variant==5) symbols.at(32+111)^=3;
        for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
        if (variant<2) Require(displayedMessages.size()==1 && displayedMessages.front()==FixtureText(2) &&
            phase_A.frame[0]>0x3fffffL && flexContinuity.VerifiedOrdinal()<0,
            "A signed standalone message needs exact delivery without restoring a disputed header");
        else Require(displayedMessages.empty(),"A zero layout, group or damaged neighbour must veto recovery");
        Require(!incompleteRows && !g_flexFragmentReassembler.ActiveCount(),"Address evidence must not create a fragment");
    }
    messageFixture=signatureFixture=false;
}
void CheckBlockLayoutMatrix(bool signedBody) {
    ResetFixture(5);
    messageFixture=true;
    signatureFixture=signedBody;
    const auto original=MessageFrame(signedBody?2:0);
    const unsigned length=(original[2]>>14)&127u;
    unsigned exact=0, shared=0, withheld=0, additional[4]={};
    for (int address=1;address<=4;++address) for (int recipients:{1,2,8,37}) {
        const int vector=address+recipients;
        const int body=vector+recipients;
        Require(body+length<=88,"Synthetic body must fit within one phase");
        long frame[200]={};
        unsigned damaged[88]={};
        const unsigned control=WithChecksum(((address-1)<<8)|(vector<<10));
        const unsigned raw=RawCodeword(control);
        for (int slot=1;slot<address;++slot) frame[slot]=WithChecksum(0);
        for (int slot=0;slot<recipients;++slot) {
            frame[address+slot]=original[1]+slot;
            frame[vector+slot]=WithChecksum((MODE_ALPHA<<4)|(body<<7)|(length<<14));
        }
        std::copy_n(original.begin()+3,length,frame+body);
        for (unsigned first=0;first<30;++first) for (unsigned second=first+1;second<31;++second)
        for (unsigned third=second+1;third<32;++third) {
            damaged[0]=raw^(1u<<first)^(1u<<second)^(1u<<third);
            frame[0]=0x400000L|((~damaged[0])&0x1fffffu);
            const auto layout=pdw::flex::RecoverAlphaBlock(frame,damaged,ecs,MODE_ALPHA);
            const auto clean=pdw::flex::RecoverAlphaBlock(frame,damaged,ecs,MODE_ALPHA,true);
            if (layout.Valid()) {
                Require(clean.addressStart==layout.addressStart && clean.vectorStart==layout.vectorStart &&
                    clean.control==layout.control,"A clean phase displaced an agreed layout");
            } else if (clean.Valid()) {
                Require(recipients==1 && clean.LayoutOnly() && clean.addressStart==address && clean.vectorStart==vector,
                    "A competing vector moved a recipient or restored disputed header bits");
                if (signedBody) {
                    frame[address]=WithChecksum(original[1]);
                    const auto veto=pdw::flex::RecoverAlphaBlock(frame,damaged,ecs,MODE_ALPHA,true);
                    frame[address]=original[1];
                    if (veto.Valid()) {
                        Require(veto.addressStart==address && veto.vectorStart==vector && veto.LayoutOnly(),
                            "An address with a valid control checksum moved the boundaries");
                        continue;
                    }
                    ++additional[address-1];
                } else ++additional[address-1];
            }
            if (!layout.Valid()) { ++withheld; continue; }
            Require(layout.addressStart==address && layout.vectorStart==vector,
                "A damaged block moved a recipient or vector boundary");
            if (layout.LayoutOnly()) ++shared;
            else {
                Require(layout.control==static_cast<long>(control),"A recovered header differed from the transmitted word");
                ++exact;
            }
        }
    }
    messageFixture=signatureFixture=false;
    if (signedBody) {
        Require(additional[0]==294 && additional[1]==108 && additional[2]==143 && additional[3]==0,
            "Verified address results differ from the independent control-word model");
        std::cout<<"Signed standalone: 545 additional exact boundaries, 0 incorrect layouts"<<std::endl;
        return;
    }
    std::cout<<"Block layouts: "<<exact<<" exact headers, "<<shared<<" layout only, "<<withheld
        <<" withheld, 0 incorrect boundaries"<<std::endl;
    Require(exact==64168 && shared==2305 && withheld==12887,"Block matrix diverged from independent parity groups");
    Require(additional[0]==146 && additional[1]==108 && additional[2]==167 && additional[3]==95,
        "Single-recipient results diverged from the independent control-word matrix");
    std::cout<<"Clean remainder: 516 additional exact boundaries, 0 incorrect layouts"<<std::endl;
}
void CheckVectorDamage(int part) {
    ResetFixture(5);
    const auto original=MessageFrame(part);
    std::copy(original.begin(),original.end(),phase_A.frame);
    const auto inspect=[] {return pdw::flex::RecoverSingleAlphaVector(phase_A.frame,phase_A.damagedWords,ecs,MODE_ALPHA);};
    const unsigned raw=RawCodeword(original[2]);
    unsigned exact=0;
    for (unsigned first=0;first<30;++first) for (unsigned second=first+1;second<31;++second)
    for (unsigned third=second+1;third<32;++third) {
        phase_A.damagedWords[2]=raw^(1u<<first)^(1u<<second)^(1u<<third);
        phase_A.frame[2]=0x400000L|((~phase_A.damagedWords[2])&0x1fffffu);
        const long candidate=inspect();
        if (candidate<0) continue;
        Require(candidate==static_cast<long>(original[2]),"Message pointer recovery changed a vector");
        ++exact;
    }
    std::cout<<"Pointer "<<part<<": "<<exact<<" exact, "<<4960-exact<<" withheld, 0 incorrect repairs"<<std::endl;
    Require(exact==(part?3985u:4062u),"Message pointer recovery coverage changed");
    for (int variant=0;variant<12;++variant) {
        std::copy(original.begin(),original.end(),phase_A.frame);
        unsigned vector=original[2];
        if (variant==0) phase_A.frame[0]^=1;
        if (variant==1) phase_A.frame[0]=WithChecksum(3u<<10);
        if (variant==2) phase_A.frame[1]|=0x400000;
        if (variant==3) phase_A.frame[1]=0x8000;
        if (variant==4) phase_A.frame[1]=0x1fffff;
        if (variant==5) phase_A.frame[3]^=1;
        if (variant==6) phase_A.frame[4]|=0x400000;
        if (variant==7) vector=WithChecksum((MODE_SECURE<<4)|(3u<<7)|(4u<<14));
        if (variant==8) vector=WithChecksum((MODE_ALPHA<<4)|(87u<<7)|(2u<<14));
        if (variant==9) vector=WithChecksum((MODE_ALPHA<<4)|(2u<<7)|(2u<<14));
        phase_A.damagedWords[2]=RawCodeword(vector)^(variant==10?15u:0x4402u);
        if (variant!=11) phase_A.frame[2]=0x400000L|((~phase_A.damagedWords[2])&0x1fffffu);
        Require(inspect()<0,"Unsafe message pointer accepted");
    }
}
void CheckFourBitDamage(int part) {
    using pdw::flex::CheckResult;
    ResetFixture(5);
    const auto original=MessageFrame(part);
    const int last=2+static_cast<int>(original[2]>>14);
    const unsigned raw=RawCodeword(original[5]);
    std::copy(original.begin(),original.end(),phase_A.frame);
    if (!part) {
        phase_A.frame[3]&=~2047L;
        phase_A.frame[4]|=85;
        unsigned checksum=1023;
        for (int index=3;index<=last;++index)
            for (unsigned shift:{0u,8u,16u}) checksum-=(phase_A.frame[index]>>shift)&255u;
        phase_A.frame[3]|=checksum&1023u;
    }
    unsigned exact=0,ambiguous=0,suspect=0,collisions=0;
    unsigned verified=0,conflicts=0;
    for (unsigned first=0;first<29;++first) for (unsigned second=first+1;second<30;++second)
    for (unsigned third=second+1;third<31;++third) for (unsigned fourth=third+1;fourth<32;++fourth) {
        const unsigned received=raw^(1u<<first)^(1u<<second)^(1u<<third)^(1u<<fourth);
        for (unsigned bit=0;bit<32;++bit) ob[bit]=static_cast<char>((received>>bit)&1u);
        const int errors=ProductionEcd();
        Require(errors==2 || errors==3,"Unexpected four-bit BCH result");
        long decoded=errors==3?0x400000L:0L;
        for (unsigned bit=0;bit<21;++bit) if (!ob[bit]) decoded|=1L<<bit;
        phase_A.frame[5]=decoded;
        phase_A.damagedWords[5]=received;
        phase_A.correctedTwice[5]=errors==2;
        const auto check=pdw::flex::CheckAlphaFragment(phase_A.frame,phase_A.damagedWords,3,4,last,ecs,true);
        const auto delivery=pdw::flex::InspectAlpha(phase_A.frame,phase_A.damagedWords,phase_A.correctedTwice,
            3,4,last,ecs,true,[](unsigned number,unsigned next) {return number==17 && !next?38:-1;});
        const auto& stronger=delivery.check;
        if (check.result==CheckResult::Matched) {
            Require(delivery.incomplete && delivery.signatureConflict && stronger.position<0,
                "The independent check missed a synthetic K collision");
            ++conflicts;
        } else if (stronger.position>=0) {
            Require(!delivery.incomplete && stronger.Read(phase_A.frame,5)==static_cast<long>(original[5]),
                "Signature selected a wrong body word");
            ++verified;
        } else Require(delivery.incomplete,"An unresolved correction was treated as trustworthy");
        if (errors==2) {
            Require(check.position<0,"A decodable word must not be replaced");
            if (check.result==CheckResult::Matched) ++collisions;
            else {
                Require(check.result==CheckResult::Failed,"K disagreement not reported");
                ++suspect;
            }
        } else if (check.result==CheckResult::Ambiguous) {
            Require(check.position<0,"Ambiguous four-bit correction leaked a candidate");
            ++ambiguous;
        } else {
            Require(check.result==CheckResult::RepairedFour && check.position==5 &&
                check.Read(phase_A.frame,5)==static_cast<long>(original[5]),"Four-bit correction changed the payload");
            ++exact;
        }
    }
    std::cout<<"Four-bit word "<<part<<": "<<exact<<" exact repairs, "<<ambiguous<<" ambiguous, "<<suspect
        <<" suspect BCH corrections, "<<collisions<<" undetectable K collisions"<<std::endl;
    Require(exact==(part?16951u:15826u) && exact+ambiguous==21080 && suspect+collisions==14880 &&
        collisions==(part?105u:150u),"Four-bit damage coverage changed");
    std::cout<<"With signature: "<<verified<<" exact, "<<35960-verified<<" withheld including "<<conflicts
        <<" detected K collisions, 0 incorrect repairs"<<std::endl;
    Require(verified==(part?35725u:35750u) && conflicts==collisions,"Signature coverage changed");
}
void CheckSignedTriples() {
    using pdw::flex::CheckResult;
    signatureFixture=true;
    ResetFixture(5);
    unsigned resolved=0;
    for (int part:{1,2,3}) {
        const auto original=MessageFrame(part);
        const int last=2+static_cast<int>(original[2]>>14);
        const unsigned raw=RawCodeword(original[5]);
        long words[200]{};
        std::copy(original.begin(),original.end(),words);
        unsigned damaged[88]{};
        bool twice[88]{};
        unsigned exact=0,ties=0;
        for (unsigned low=0;low<30;++low) for (unsigned middle=low+1;middle<31;++middle)
        for (unsigned high=middle+1;high<32;++high) {
            damaged[5]=raw^(1u<<low)^(1u<<middle)^(1u<<high);
            words[5]=0x400000L|((~damaged[5])&0x1fffffu);
            const auto inspect=[&](bool verified, int prefix) {
                return pdw::flex::InspectAlpha(words,damaged,twice,3,4,last,ecs,verified,
                    [prefix](unsigned number,unsigned next) {return number==17 && !next?prefix:-1;});
            };
            const auto before=inspect(false,-1);
            const auto after=inspect(true,38);
            if (before.check.result==CheckResult::Ambiguous) {
                Require(before.incomplete && !before.signatureRepair && before.check.position<0,
                    "Unverified frame authorised a three-bit tie");
                if (part==1) Require(inspect(true,-1).incomplete,"A missing prefix resolved a tie");
                ++ties;
            }
            if (after.check.position>=0) {
                Require(after.check.result==CheckResult::Repaired && !after.incomplete &&
                    after.check.Read(words,5)==static_cast<long>(original[5]) &&
                    after.signatureRepair==(before.check.result==CheckResult::Ambiguous),
                    "A signed three-bit repair changed the original text or verdict");
                ++exact;
            } else Require(after.incomplete && after.check.result==CheckResult::Ambiguous,
                "An unresolved three-bit tie was not withheld");
        }
        std::cout<<"Signed three-bit word "<<part<<": "<<4960-ties<<" K only, "<<exact<<" exact, "<<4960-exact
            <<" withheld, 0 wrong"<<std::endl;
        Require(exact==4960 && ties==(part==1?140u:part==2?160u:219u),"Signed three-bit fixture coverage changed");
        resolved+=exact-(4960-ties);
        if (part==1) {
            words[5]=0x1464c9L;
            const int prefix=127-pdw::flex::AlphaSum(words,4,last,false);
            words[3]&=~1023L;
            unsigned checksum=1023;
            for (int index=3;index<=last;++index)
                checksum-=pdw::flex::CheckContribution(static_cast<unsigned>(words[index]),index==3);
            words[3]|=checksum&1023u;
            damaged[5]=RawCodeword(0x1464c9u)^(1u<<3)^(1u<<10)^(1u<<12);
            Require(damaged[5]==(RawCodeword(0x1070c1u)^(1u<<18)^(1u<<21)^(1u<<26)),"Invalid tie construction");
            words[5]=0x400000L|((~damaged[5])&0x1fffffu);
            const auto tie=pdw::flex::InspectAlpha(words,damaged,twice,3,4,last,ecs,true,
                [prefix](unsigned,unsigned){return prefix;});
            Require(tie.incomplete && tie.check.result==CheckResult::Ambiguous && tie.check.position<0 &&
                !tie.signatureRepair && pdw::flex::CheckSignedBody(words,damaged,3,4,last,5,prefix,ecs).result==CheckResult::Ambiguous,
                "A competing three-bit candidate sharing K and S was accepted");
        }
    }
    Require(resolved==519,"Unexpected count of three-bit ties resolved");
    signatureFixture=false;
}
void CheckPairMatrix(unsigned leftWord,unsigned rightWord,bool ending,unsigned expectedK,unsigned expectedTies) {
    using namespace pdw::flex;
    const auto candidates=[](unsigned body) {
        const unsigned code=RawCodeword(body);
        std::vector<TripleCandidates> results;
        results.reserve(4960);
        for (unsigned low=0;low<30;++low) for (unsigned middle=low+1;middle<31;++middle)
        for (unsigned high=middle+1;high<32;++high) {
            const unsigned received=code^(1u<<low)^(1u<<middle)^(1u<<high);
            results.push_back(FindTripleCandidates(received,ecs));
        }
        return results;
    };
    const auto left=candidates(leftWord),right=candidates(rightWord);
    const auto octets=[](unsigned word){return (word&255u)+((word>>8)&255u)+(word>>16);};
    const auto characters=[](unsigned word){
        unsigned total=0;
        for (unsigned shift:{0u,7u,14u}) {
            const unsigned character=(word>>shift)&127u;
            if (character!=3u) total+=character;
        }
        return total;
    };
    const unsigned sum=(1023u-octets(leftWord)-octets(rightWord))&1023u;
    const int target=static_cast<int>((characters(leftWord)+characters(rightWord))&127u);
    unsigned exact=0,withheld=0,fragmentOnly=0;
    for (const auto& primary:left) for (const auto& secondary:right) {
        auto match=MatchTriples(primary,secondary,sum,false,5,6);
        if (match.result==CheckResult::Ambiguous) match=MatchTriples(primary,secondary,sum,false,5,6,target,ending);
        else ++fragmentOnly;
        if (match.result==CheckResult::Ambiguous) {
            Require(match.position<0 && match.secondPosition<0,"Pair tie leaked a candidate");
            ++withheld;
            continue;
        }
        Require(match.result==CheckResult::Repaired && match.position==5 && match.secondPosition==6 &&
            match.replacement==static_cast<long>(leftWord) && match.secondReplacement==static_cast<long>(rightWord),
            "Paired matrix accepted a wrong word or lost the true pair");
        ++exact;
    }
    std::cout<<"Cartesian pair "<<leftWord<<" / "<<rightWord<<": "<<fragmentOnly<<" K only, "<<exact<<" exact, "<<withheld
        <<" withheld, 0 wrong"<<std::endl;
    Require(exact+withheld==24601600 && fragmentOnly==expectedK && withheld==expectedTies,
        "Cartesian pair counts differ from the independent checksum model");
}
void CheckEndingPairs() {
    using namespace pdw::flex;
    nativeSplitFixture=signatureFixture=true;
    ResetFixture(5);
    unsigned invalid[25]{};
    for (unsigned damagedMask:{0u,1u,8u}) {
        std::copy(std::begin(ecs),std::end(ecs),invalid);
        invalid[damagedMask]=damagedMask==8?invalid[0]:1024u;
        Require(!FindTripleCandidates(7u,invalid).count && CheckFourBitBody(15u,invalid,5,0).result==CheckResult::Failed,
            "Invalid parity mask index was used to repair text");
    }
    ReceptionCounters counts;
    for (int part:{1,2,3}) {
        const auto original=MessageFrame(part);
        const int last=2+static_cast<int>(original[2]>>14);
        const int left=5;
        long words[200]{};
        std::copy(original.begin(),original.end(),words);
        unsigned damaged[88]{};
        bool twice[88]{};
        const auto inspect=[&](bool verified,int prefix) {
            return InspectAlpha(words,damaged,twice,3,4,last,ecs,verified,
                [prefix](unsigned number,unsigned next){return number==17 && !next?prefix:-1;});
        };
        const auto damage=[&](int position,unsigned mask) {
            damaged[position]=RawCodeword(original[position])^mask;
            words[position]=0x400000L|((~damaged[position])&0x1fffffu);
        };
        const auto withheld=[](const AlphaDelivery& result) {
            return result.incomplete && !result.signatureRepair && !result.endingRepair &&
                result.check.position<0 && result.check.secondPosition<0;
        };
        damage(left,7u);
        damage(last,part==1?0x105u:part==2?11u:7u);
        Require(withheld(inspect(false,38)),"Unverified pair reached the text");
        if (part==1) Require(withheld(inspect(true,-1)),"Paired ending used an absent prefix");
        twice[3]=true;
        Require(withheld(inspect(true,38)),"Uncertain header authorised a paired ending");
        twice[3]=false;
        twice[4]=true;
        Require(withheld(inspect(true,38)),"Another two-bit correction authorised a paired ending");
        twice[4]=false;
        const auto result=inspect(true,38);
        Require(!result.incomplete && result.signatureRepair && result.endingRepair &&
            result.check.Read(words,left)==static_cast<long>(original[left]) &&
            result.check.Read(words,last)==static_cast<long>(original[last]),
            "Two damaged words including the last remained split despite a unique whole-message check");
        result.Record(counts);
        damage(left,part==1?0x203u:part==2?0x403u:0x13u);
        damage(last,part==1?0x205u:part==2?0x1410u:0x13u);
        const auto tied=inspect(true,38);
        Require(withheld(tied) && tied.check.result==CheckResult::Ambiguous,"Paired ending collision escaped");
        tied.Record(counts);
    }
    Require(counts.signatureRepairs.load()==3 && counts.signaturePairs.load()==3 &&
        counts.signatureEndings.load()==3 && counts.kRepaired.load()==3 && counts.kFailed.load()==3,
        "Paired ending must be counted once, in both subsets");
    const auto pack=[](const char (&text)[4]) {
        return static_cast<unsigned>(text[0]|(text[1]<<7)|(text[2]<<14));
    };
    CheckPairMatrix(pack("PLE"),pack("TE\3"),true,21951605,8771);
    CheckPairMatrix(pack("XT "),pack("A\3\3"),true,22177839,1996);
    CheckPairMatrix(pack("XT "),pack("A\0\0"),true,22665752,1996);
    CheckPairMatrix(pack("ICE"),pack("END"),true,21261920,17161);
    nativeSplitFixture=signatureFixture=false;
}
void CheckSignedPairs() {
    using pdw::flex::CheckResult;
    signatureFixture=true;
    ResetFixture(5);
    pdw::flex::ReceptionCounters counts;
    unsigned resolved=0;
    for (int part:{1,2,3}) {
        const auto original=MessageFrame(part);
        const int last=2+static_cast<int>(original[2]>>14);
        const int left=part==1?4:5, right=left+1;
        const unsigned expectedK[]={21511207,21649995,21457190};
        const unsigned expectedTies[]={19171,36885,45878};
        CheckPairMatrix(original[left],original[right],false,expectedK[part-1],expectedTies[part-1]);
        const unsigned leftCode=RawCodeword(original[left]),rightCode=RawCodeword(original[right]);
        long words[200]{};
        std::copy(original.begin(),original.end(),words);
        unsigned damaged[88]{};
        bool twice[88]{};
        const auto inspect=[&](bool verified,int prefix) {
            return pdw::flex::InspectAlpha(words,damaged,twice,3,4,last,ecs,verified,
                [prefix](unsigned number,unsigned next){return number==17 && !next?prefix:-1;});
        };
        const auto damage=[&](int position,unsigned received) {
            damaged[position]=received;
            words[position]=0x400000L|((~received)&0x1fffffu);
        };
        unsigned exact=0,ties=0;
        for (unsigned low=0;low<30;++low) for (unsigned middle=low+1;middle<31;++middle)
        for (unsigned high=middle+1;high<32;++high) {
            const unsigned mask=(1u<<low)|(1u<<middle)|(1u<<high);
            damage(left,leftCode^mask);
            damage(right,rightCode^((mask<<11)|(mask>>21)));
            const auto before=inspect(false,-1);
            const auto after=inspect(true,38);
            const bool tied=before.check.result==CheckResult::Ambiguous;
            after.Record(counts);
            if (tied) {
                ++ties;
                Require(before.incomplete && !before.signatureRepair && before.check.position<0,
                    "Unverified paired damage exposed a replacement");
                if (part==1) Require(inspect(true,-1).incomplete,"Paired repair used a missing prefix");
                twice[3]=true;
                Require(inspect(true,38).incomplete,"Uncertain header authorised paired correction");
                twice[3]=false;
                twice[last]=true;
                Require(inspect(true,38).incomplete,"Additional two-bit repair authorised paired correction");
                twice[last]=false;
            }
            if (after.check.position>=0) {
                Require(!after.incomplete && after.check.result==CheckResult::Repaired && after.signatureRepair==tied &&
                    after.check.Read(words,left)==static_cast<long>(original[left]) &&
                    after.check.Read(words,right)==static_cast<long>(original[right]),"Paired recovery changed the original text");
                ++exact;
                if (tied) ++resolved;
            } else Require(tied && after.incomplete && after.check.secondPosition<0,
                "Unresolved paired damage was not withheld together");
        }
        std::cout<<"Signed pair "<<part<<": "<<4960-ties<<" K only, "<<exact<<" exact, "<<4960-exact
            <<" withheld, 0 wrong"<<std::endl;
        Require(exact==(part==1?4947u:4957u) && ties==(part==1?618u:part==2?617u:601u),
            "Signed paired damage coverage changed");
        for (int invalid:{left-1,left,last,88})
            Require(pdw::flex::CheckSignedBody(words,damaged,3,4,last,left,part==1?38:0,ecs,invalid).result==CheckResult::Unchecked,
                "Invalid paired offsets admitted a repair");
        if (part==1) {
            words[left]=static_cast<long>(original[left]);
            words[right]=0x1464c9L;
            const int prefix=127-pdw::flex::AlphaSum(words,4,last,false);
            words[3]&=~1023L;
            unsigned checksum=1023;
            for (int index=3;index<=last;++index)
                checksum-=pdw::flex::CheckContribution(static_cast<unsigned>(words[index]),index==3);
            words[3]|=checksum&1023u;
            damage(left,leftCode^7u);
            damage(right,RawCodeword(0x1464c9u)^(1u<<3)^(1u<<10)^(1u<<12));
            const auto collision=inspect(true,prefix);
            Require(collision.incomplete && collision.check.result==CheckResult::Ambiguous &&
                collision.check.position<0 && collision.check.secondPosition<0 && !collision.signatureRepair,
                "A paired collision sharing both checks exposed a replacement");
        }
    }
    const pdw::flex::AlphaTotals totals(counts);
    Require(resolved==1817 && counts.signatureRepairs.load()==resolved && counts.signaturePairs.load()==resolved &&
        totals.Passed()==14861 && totals.Checked()==14880 && totals.failed==19,"Incorrect paired fragment counts");
    pdw::flex::AlphaDelivery conflict;
    conflict.check.result=CheckResult::Matched;
    conflict.signatureConflict=true;
    conflict.Record(counts);
    const pdw::flex::AlphaTotals withheld(counts);
    Require(withheld.Passed()==totals.Passed() && withheld.Checked()==totals.Checked()+1 && withheld.conflicts==1,
        "A K collision inflated the verified fragment rate");
    signatureFixture=false;
}
void CheckEndingDamage() {
    signatureFixture=true;
    const unsigned expectedWithheld[]={120,120,315,90};
    const unsigned expectedConflicts[]={105,105,180,60};
    Require(pdw::flex::AlphaWordSum('T'|(3u<<7),false,true)=='T' &&
        pdw::flex::AlphaWordSum('T'|(3u<<7),false,false)<0 &&
        pdw::flex::AlphaWordSum('T'|(3u<<7)|('X'<<14),false,true)<0 &&
        pdw::flex::AlphaWordSum(0,true,true)<0 && pdw::flex::AlphaWordSum(127,false,true)<0,
        "Invalid padding, signature or character accepted");
    for (int sample:{1,2,3,4}) {
        ResetFixture(5);
        const int part=sample==4?1:sample;
        const int prefix=sample==4?58:38;
        auto original=MessageFrame(part,sample==4);
        const int last=2+static_cast<int>(original[2]>>14);
        if (sample==4) {
            original[last]&=127u;
            original[3]&=~1023u;
            unsigned checksum=1023;
            for (int index=3;index<=last;++index)
                for (unsigned shift:{0u,8u,16u}) checksum-=(original[index]>>shift)&255u;
            original[3]|=checksum&1023u;
        }
        const unsigned raw=RawCodeword(original[last]);
        long words[200]{};
        std::copy(original.begin(),original.end(),words);
        unsigned damaged[88]{};
        bool twice[88]{};
        const auto inspect=[&](bool verified,int knownPrefix) {
            return pdw::flex::InspectAlpha(words,damaged,twice,3,4,last,ecs,verified,
                [knownPrefix](unsigned number,unsigned next){return number==17 && !next?knownPrefix:-1;});
        };
        for (unsigned low=0;low<31;++low) for (unsigned high=low+1;high<32;++high) {
            twice[last]=true;
            damaged[last]=raw^(1u<<low)^(1u<<high);
            const auto corrected=inspect(true,prefix);
            Require(!corrected.incomplete && corrected.check.result==pdw::flex::CheckResult::Matched &&
                corrected.check.position<0 && !corrected.endingRepair,"Correct two-bit ending was replaced or withheld");
        }
        for (bool four:{false,true}) {
            unsigned exact=0,withheld=0,wrong=0,assisted=0,collisions=0;
            for (unsigned low=0;low<30;++low) for (unsigned middle=low+1;middle<31;++middle)
            for (unsigned high=middle+1;high<32;++high)
            for (unsigned extra=four?high+1:31;extra<32;++extra) {
                const unsigned mask=(1u<<low)|(1u<<middle)|(1u<<high)|(four?1u<<extra:0u);
                damaged[last]=raw^mask;
                for (unsigned bit=0;bit<32;++bit) ob[bit]=static_cast<char>((damaged[last]>>bit)&1u);
                const int errors=ProductionEcd();
                Require(errors==3 || (four && errors==2),"Unexpected ending BCH result");
                twice[last]=errors==2;
                words[last]=errors==3?0x400000L:0L;
                for (unsigned bit=0;bit<21;++bit) if (!ob[bit]) words[last]|=1L<<bit;
                const auto delivery=inspect(true,prefix);
                Require(delivery.endingRepair==delivery.signatureRepair,"Wrong repair category for last word");
                if (delivery.incomplete) {
                    Require(delivery.check.position<0,"Unresolved ending leaked a replacement");
                    ++withheld;
                    if (delivery.signatureConflict) ++collisions;
                } else if (delivery.check.Read(words,last)==static_cast<long>(original[last])) {
                    ++exact;
                    if (delivery.signatureRepair) {
                        ++assisted;
                        if (assisted==1) {
                            Require(!inspect(false,prefix).signatureRepair,"Unverified frame authorised ending recovery");
                            if (part==1) Require(inspect(true,-1).incomplete,"Ending used an absent prefix");
                            twice[3]=true;
                            Require(!inspect(true,prefix).signatureRepair,"Uncertain header authorised ending recovery");
                            twice[3]=false;
                        }
                    }
                } else ++wrong;
            }
            std::cout<<"Ending "<<sample<<" / "<<(four?4:3)<<" bits: "<<exact<<" exact, "<<assisted<<" assisted, "
                <<withheld<<" withheld, "<<collisions<<" conflicts, "<<wrong<<" wrong"<<std::endl;
            Require(exact+withheld==(four?35960u:4960u) && !wrong && assisted &&
                withheld==(four?expectedWithheld[sample-1]:0u) && collisions==(four?expectedConflicts[sample-1]:0u),
                "Damaged last word was lost, truncated or decoded incorrectly");
        }
    }
    signatureFixture=false;
}
void CheckSignedDelivery() {
    signatureFixture=true;
    const auto& counts=pdw::flex::Reception();
    for (int trial=0;trial<10;++trial) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        const auto repairs=counts.signatureRepairs.load(), conflicts=counts.signatureConflicts.load();
        auto first=AdjacentFrame(0,3,40,0);
        auto last=AdjacentFrame(1,3,41,0);
        if (trial==9) for (unsigned bit:{0u,2u,8u,17u}) last.at(32+158+8*bit)^=3;
        else if (trial==1) for (unsigned bit:{1u,25u,26u,31u}) last.at(32+157+8*bit)^=3;
        else if (trial==2) for (unsigned bit:{1u,2u}) last.at(32+157+8*bit)^=3;
        else if (trial>=7) for (unsigned bit:{1u,9u,25u}) last.at(32+157+8*bit)^=3;
        else for (unsigned bit:{0u,1u,2u,3u}) last.at(32+157+8*bit)^=3;
        if (trial==4 || trial==8) first[256+111]^=3;
        if (trial==5) last[32+111]^=3;
        if (trial==6) {
            first.insert(first.end(),last.begin(),last.end());
            for (int index=0;index<128;++index) first.push_back((index%2)?0:3);
            Replay(Modulate(first,false,false,1),5,8191);
        } else {
            fixtureClockMs=1000;
            for (int symbol:first) frame_flex(static_cast<char>(symbol));
            if (trial==0) {
                const auto prefix=[](unsigned address,unsigned number,unsigned type,unsigned next,unsigned now) {
                    return g_flexFragmentReassembler.VerifiedPrefix(address,number,type,next,now);
                };
                Require(prefix(123456,17,MODE_ALPHA,0,241000)==38 && prefix(123457,17,MODE_ALPHA,0,1000)<0 &&
                    prefix(123456,16,MODE_ALPHA,0,1000)<0 && prefix(123456,17,MODE_SECURE,0,1000)<0 &&
                    prefix(123456,17,MODE_ALPHA,1,1000)<0 && prefix(123456,17,MODE_ALPHA,0,241001)<0 &&
                    prefix(123456,17,MODE_ALPHA,0,999)<0,"Signature evidence escaped the precise live chain");
            }
            fixtureClockMs=trial==3?241001:31000;
            for (int symbol:last) frame_flex(static_cast<char>(symbol));
        }
        const bool repaired=trial==0 || trial==6 || trial==7;
        Require(counts.signatureRepairs.load()==repairs+(repaired?1u:0u) &&
            counts.signatureConflicts.load()==conflicts+(trial==1 || trial==9?1u:0u),"Incorrect signature verdict");
        if (repaired || trial==2) Require(displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" &&
            !incompleteRows && !g_flexFragmentReassembler.ActiveCount(),"Signed message did not arrive exactly once");
        else Require(incompleteRows==1 && displayedMessages.size()==1 && g_flexFragmentReassembler.ActiveCount()==1,
            "An unsupported or conflicting signature produced a completed join");
    }
    signatureFixture=false;
}
void CheckFragmentDelivery() {
    messageFixture=true;
    fragmentFixture=true;
    nativeSplitFixture=true;
    for (int part:{0,1}) {
        CheckVectorDamage(part);
        CheckFourBitDamage(part);
    }
    CheckEndingDamage();
    CheckSignedTriples();
    CheckSignedPairs();
    CheckSignedDelivery();
    unsigned lost=0,incorrect=0;
    const auto& counters=pdw::flex::Reception();
    for (int damagedPart:{0,1}) for (int variant=0;variant<7;++variant) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        const auto withheld=counters.kSuspect.load(), recovered=counters.kFourBit.load();
        const auto pointers=counters.recoveredVectors.load();
        for (int part=0;part<2;++part) {
            if (part && variant>=4) break;
            fixtureClockMs=1000+part*30000;
            auto symbols=AdjacentFrame(part,3,20+16*part,0);
            if (part==damagedPart || variant>=4) {
                const size_t sync=part?32:256;
                if (variant==0 || variant==4) DamageCodeword(symbols,sync,2);
                else if (variant==1) for (unsigned bit=0;bit<4;++bit) symbols.at(sync+157+8*bit)^=3;
                else if (variant==3) for (unsigned bit:{0u,1u}) symbols.at(sync+157+8*bit)^=3;
                else for (unsigned bit:{0u,1u,2u,4u}) symbols.at(sync+157+8*bit)^=3;
                if (variant==4 || variant==5) symbols.at(sync+111)^=3;
                if (variant==6) for (unsigned bit:{3u,4u}) symbols.at(sync+156+8*bit)^=3;
            }
            for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
        }
        const bool exact=displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" &&
            !incompleteRows && !g_flexFragmentReassembler.ActiveCount();
        if (variant==0 && (!exact || counters.recoveredVectors.load()!=pointers+1)) ++lost;
        if (variant==1 && (incompleteRows!=1 || counters.kSuspect.load()!=withheld+1 ||
            displayedMessages.size()!=1 || g_flexFragmentReassembler.ActiveCount()!=1)) ++incorrect;
        if (variant==2 || variant==3) Require(exact,"Recoverable body damage lost exact text");
        Require(counters.kFourBit.load()==recovered+(variant==2?1u:0u),"Four-bit recovery escaped its evidence gates");
        if (variant>=4) Require(!g_flexFragmentReassembler.ActiveCount() && counters.recoveredVectors.load()==pointers &&
            (variant==4?displayedMessages.empty():incompleteRows==1),"Unverified frame admitted a recovered fragment");
    }
    std::cout<<"Lost vector pairs: "<<lost<<"; unchecked wrong joins: "<<incorrect<<std::endl;
    Require(!lost && !incorrect,"Vector damage lost a fragment or four-bit damage produced an incorrect join");
    for (bool ending:{false,true}) for (int scenario:{1,2,3,7,10}) {
        signatureFixture=ending;
        const auto recovered=counters.kFourBit.load(), pointers=counters.recoveredVectors.load();
        const auto endings=counters.signatureEndings.load();
        auto stream=AdjacentFrame(0,3,20,0);
        auto tail=AdjacentFrame(1,3,21,0);
        if (ending) {
            for (unsigned bit:{0u,1u,2u,3u}) tail.at(32+158+8*bit)^=3;
        } else {
            DamageCodeword(stream,256,2);
            for (unsigned bit:{0u,1u,2u,4u}) tail.at(32+157+8*bit)^=3;
        }
        stream.insert(stream.end(),tail.begin(),tail.end());
        for (unsigned index=0;index<128;++index) stream.push_back((index%2)?0:3);
        Replay(Modulate(stream,false,false,scenario),5,(scenario%2)?8191:32768);
        Require(displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" &&
            !incompleteRows && !g_flexFragmentReassembler.ActiveCount() && counters.kFourBit.load()==recovered+1 &&
            counters.recoveredVectors.load()==pointers+(ending?0u:1u) && counters.signatureEndings.load()==endings+(ending?1u:0u),
            "Modulated damaged pair failed end-to-end recovery");
    }
    std::cout<<"10/10 exact impaired IQ pairs, 0 incomplete"<<std::endl;
    signatureFixture=false;
    nativeSplitFixture=false;
    fragmentFixture=false;
    messageFixture=false;
}
void CheckDamagedFragmentWords() {
    CheckFragmentDelivery();
    messageFixture=true;
    fragmentFixture=true;
    nativeSplitFixture=true;
    CheckEveryTriple();
    CheckPairedDamage();
    CheckDamagedBlockHeader();
    CheckInvalidAlphaExtents();
    for (bool paired:{false,true}) for (unsigned damagedWord:{4u,3u}) for (int damagedPart:{0,1}) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        for (int part=0;part<2;++part) {
            fixtureClockMs=1000+part*30000;
            auto symbols=AdjacentFrame(part,3,20+16*part,0);
            if (part==damagedPart) {
                DamageCodeword(symbols,part?32:256,damagedWord);
                if (paired) DamageCodeword(symbols,part?32:256,damagedWord+1);
            }
            for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
        }
        Require(errorsByCount[3]==(paired?2u:1u),"Unexpected failed BCH count in the fragment pair");
        Require(displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" &&
            !g_flexFragmentReassembler.ActiveCount(),damagedWord==3?
            "A damaged FLEX header split a delayed pair":"A damaged FLEX word corrupted the joined text");
    }
    nativeSplitFixture=false;
    fragmentFixture=false;
    messageFixture=false;
}
std::vector<unsigned char> RepeatedMessageIq(bool filteredRepeat) {
    std::vector<int> stream;
    const std::vector<int> parts=filteredRepeat?std::vector<int>{0,1,0,1,0,1,2,3}:std::vector<int>{0,1,2,0,1,0,1};
    for (unsigned index=0;index<parts.size();++index) {
        auto symbols=AdjacentFrame(index?1:0,2,24+index,0);
        auto words=MessageFrame(parts[index],!filteredRepeat && index>=2 && index<=4);
        if (filteredRepeat && index<6) {
            const unsigned recipients[]={123458,123456,123457};
            words[1]=32768+recipients[index/2];
        }
        const size_t sync=index?32:256;
        for (unsigned word=0;word<words.size();++word) {
            const auto encoded=Codeword(words[word]^0x1fffffu);
            const size_t base=sync+152+256*(word/8)+word%8;
            for (unsigned bit=0;bit<32;++bit) symbols.at(base+bit*8)=encoded[bit]?0:3;
        }
        stream.insert(stream.end(),symbols.begin(),symbols.end());
    }
    for (int index=0;index<128;++index) stream.push_back((index%2)?0:3);
    return Modulate(stream,false,false,1);
}
std::vector<unsigned char> AdjacentIq(bool pairedEnding, bool clean=false) {
    std::vector<int> stream;
    for (int part=0;part<4;++part) {
        auto symbols=AdjacentFrame(part,2,24u+part,signatureFixture?0:part==0?3:part==1?4:0);
        if (clean) {
            stream.insert(stream.end(),symbols.begin(),symbols.end());
            continue;
        }
        if (signatureFixture) {
            if (part==0) DamageBlockLayout(symbols,256,pairedEnding?std::array<unsigned,3>{2,9,28}:std::array<unsigned,3>{0,1,5});
            if (part==1 && pairedEnding) {
                for (unsigned bit:{0u,1u,2u}) symbols.at(32+157+8*bit)^=3;
                for (unsigned bit:{0u,2u,8u}) symbols.at(32+158+8*bit)^=3;
            } else if (part==1 || part==2) {
                const unsigned position=part==1?6u:5u;
                for (unsigned bit=0;bit<4;++bit) symbols.at(32+152+position+8*bit)^=3;
            }
            if (part==3) {
                for (unsigned bit:{0u,9u,16u}) symbols.at(32+157+8*bit)^=3;
                for (unsigned bit:{0u,1u,2u}) symbols.at(32+158+8*bit)^=3;
            }
        } else if (part<2) {
            const size_t sync=part?32:256;
            const unsigned damaged=part?3:4;
            DamageCodeword(symbols,sync,damaged);
            DamageCodeword(symbols,sync,damaged+1);
            for (int bit=0;bit<16;++bit) symbols[sync+64+bit]=((0x5939u>>(15-bit))&1)?0:3;
            if (part==1) for (int bit:{9,22}) symbols[sync+80+bit]^=3;
        } else DamageCodeword(symbols,32,part==2?0:2);
        stream.insert(stream.end(),symbols.begin(),symbols.end());
    }
    for (int index=0;index<128;++index) stream.push_back((index % 2) ? 0 : 3);
    return Modulate(stream,false,false,1);
}
void CheckIsolatedSplitFrames() {
    messageFixture=true;
    fragmentFixture=true;
    nativeSplitFixture=true;
    for (bool inverted:{false,true}) for (int variant=0;variant<13;++variant) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        for (int part=0;part<2;++part) {
            auto symbols=AdjacentFrame(part,4,21+part*5,variant==4?7:3+variant%4);
            const size_t sync=part?32:256;
            for (int bit=0;bit<16;++bit) symbols[sync+64+bit]=((0x5939u>>(15-bit))&1)?0:3;
            if (variant==5) for (int bit=0;bit<3;++bit) symbols[sync+64+bit]^=3;
            if (variant==6) symbols[sync+111]^=3;
            if (variant==7 || variant==8) {
                unsigned info=WithChecksum(((variant==8?15u:4u)<<4)|(21u<<8));
                if (variant==7) info^=1u;
                const auto damaged=Codeword(info^0x1fffffu);
                for (size_t bit=0;bit<32;++bit) symbols[sync+80+bit]=damaged[bit]?0:3;
            }
            if (variant==9) Profile.flex_1600=false;
            if (variant==10) symbols[sync+70]^=3;
            if (variant==11) for (int bit=0;bit<16;++bit) symbols[sync+bit]^=3;
            for (size_t index=0;index<symbols.size();++index) {
                if (variant==12 && index==sync+75) flex_reset();
                const bool flip=inverted && (variant==6 || (part==0 && index<sync+112));
                frame_flex(static_cast<char>(symbols[index]^(flip?3:0)));
            }
            for (int idle=0;idle<12500;++idle) frame_flex(3);
        }
        if (variant<4 || variant==10) {
            Require(headers==2 && Profile.invert!=inverted && !errorsByCount[1] && !errorsByCount[2] && !errorsByCount[3] &&
                displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE",
                "Protected acquisition must recover exact separated FLEX parts without earlier frame timing");
        } else {
            Require(headers==0 && Profile.invert && displayedMessages.empty() && !bFlexActive && g_flexFragmentReassembler.ActiveCount()==0,
                "Bad extended sync, FIW checksum, cycle, parity, disabled mode or reset must not produce a fragment");
        }
    }
    nativeSplitFixture=false;
    fragmentFixture=false;
    messageFixture=false;
}
void CheckSplitAccuracy() {
    messageFixture=true;
    fragmentFixture=true;
    nativeSplitFixture=true;
    std::mt19937 random(6002601);
    const auto start=AdjacentFrame(0,0,0,0);
    const auto end=AdjacentFrame(1,0,0,0);
    std::array<unsigned,64> positions{};
    for (unsigned index=0;index<positions.size();++index) positions[index]=index;
    for (unsigned trial=0;trial<1024;++trial) {
        const auto send=[&](bool first,bool invalid) {
            auto symbols=first?start:end;
            const size_t offset=first?256:32;
            const unsigned ordinal=(trial*37u+(first?0:1))%1920;
            const unsigned control=WithChecksum(((ordinal/128)<<4)|((ordinal%128)<<8));
            auto information=Codeword((control^0x1fffffu)^(invalid && trial%2?1u:0u));
            if (invalid && trial%2==0) information[random()%32]^=1;
            for (size_t bit=0;bit<32;++bit) symbols[offset+80+bit]=information[bit]?0:3;
            for (int bit=0;bit<16;++bit) symbols[offset+64+bit]=((0x5939u>>(15-bit))&1)?0:3;
            std::shuffle(positions.begin(),positions.end(),random);
            for (unsigned index=0;index<3+trial%4;++index) symbols[offset+positions[index]]^=3;
            for (int symbol:symbols) {
                const bool inverted=((trial/4)%2==1)==Profile.invert;
                frame_flex(static_cast<char>(inverted?symbol^3:symbol));
            }
        };
        ResetFixture(5); compareFixture=false; Profile.flexFragmentReassemblyEnabled=true;
        send(true,true);
        Require(!headers && displayedMessages.empty() && !g_flexFragmentReassembler.ActiveCount() && Profile.invert,
            "Invalid frame information produced a false header or changed polarity");
        send(true,false);
        if (trial%16>=8) for (int idle=0;idle<3750;++idle) frame_flex(3);
        send(false,false);
        Require(headers==2 && displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" &&
            !g_flexFragmentReassembler.ActiveCount(),"Damaged-header stress case did not deliver a single exact message");
    }
    std::cout<<"1024/1024 exact synthetic FLEX joins; 0/1024 invalid headers accepted"<<std::endl;
    nativeSplitFixture=false;
    fragmentFixture=false;
    messageFixture=false;
}
void CheckDamagedFrameInformation() {
    messageFixture=true;
    fragmentFixture=true;
    nativeSplitFixture=true;
    const auto start=AdjacentFrame(0,14,127,0);
    const auto tail=AdjacentFrame(1,0,0,4);
    unsigned recovered=0, rejected=0;
    const auto check=[&](unsigned first,unsigned second,bool inverted,unsigned fault) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        auto prefix=start;
        auto symbols=tail;
        if (fault==1) prefix[256+80]^=3;
        if (fault==2) symbols=AdjacentFrame(1,0,1,4);
        if (fault==3) symbols=AdjacentFrame(1,0,0,4,1);
        if (fault==4) symbols=AdjacentFrame(1,0,0,6);
        const size_t sync=fault==3?33:32;
        for (int bit=0;bit<16;++bit) symbols[sync+64+bit]=((0x5939u>>(15-bit))&1)?0:3;
        if (fault==5) symbols[sync+64]^=3;
        if (fault==6) symbols[sync+103]^=3;
        if (fault==7) {
            const auto invalid=Codeword((WithChecksum(0)^1u)^0x1fffffu);
            for (unsigned bit=0;bit<32;++bit) symbols[sync+80+bit]=invalid[bit]?0:3;
        }
        symbols[sync+80+first]^=3;
        if (first!=second) symbols[sync+80+second]^=3;
        for (int symbol:prefix) frame_flex(static_cast<char>(symbol));
        for (size_t index=0;index<symbols.size();++index) {
            const bool flip=inverted && (fault || index<sync+112);
            frame_flex(static_cast<char>(flip?symbols[index]^3:symbols[index]));
        }
        if (fault) {
            Require(headers==1 && Profile.invert && displayedMessages.empty() &&
                g_flexFragmentReassembler.ActiveCount()==1 && !bFlexActive,
                "Unverified frame information must not commit a continuation or switch polarity");
            ++rejected;
        } else {
            Require(headers==2 && Profile.invert!=inverted && errorsByCount[first==second?1:2]==1 &&
                !errorsByCount[3] && !flexContinuity.VerifiedInfo() && displayedMessages.size()==1 &&
                displayedMessages.front()=="SYNTHETIC FLEX COMPLETE" && !g_flexFragmentReassembler.ActiveCount(),
                "Correctable frame information and a damaged sync split a verified adjacent continuation");
            ++recovered;
        }
    };
    for (bool inverted:{false,true}) {
        for (unsigned first=0;first<32;++first) for (unsigned second=first;second<32;++second)
            check(first,second,inverted,0);
        for (unsigned fault=1;fault<=7;++fault) check(1,13,inverted,fault);
    }
    std::cout<<"Adjacent frame information: "<<recovered<<" exact, "<<rejected<<" rejected controls"<<std::endl;
    nativeSplitFixture=false;
    fragmentFixture=false;
    messageFixture=false;
}
void CheckRapidReuse() {
    nativeSplitFixture=fragmentFixture=messageFixture=signatureFixture=true;
    const auto transmit=[](int part,unsigned ordinal,unsigned prefixChange,unsigned tailChange,bool trusted=true) {
        auto words=MessageFrame(part);
        if (part==0) {
            const unsigned signature=(words[4]-prefixChange-tailChange)&127u;
            words[4]=((words[4]&~127u)+(prefixChange<<7))|signature;
        } else words[4]+=tailChange;
        words[3]&=~1023u;
        unsigned check=1023;
        for (unsigned index=3;index<3+(words[2]>>14);++index)
            for (unsigned shift=0;shift<=16;shift+=8) check-=(words[index]>>shift)&255u;
        words[3]|=check&1023u;
        std::copy(words.begin(),words.end(),phase_A.frame);
        flexContinuity.Begin(false);
        flexContinuity.Information((ordinal/128)%15,ordinal%128,trusted);
        flexContinuity.ConfirmBlock(true,true);
        phase='A';
        phase_A.showframe(1,2);
        fixtureClockMs+=1875;
    };
    for (unsigned variant=0;variant<13;++variant) {
        ResetFixture(5);
        Profile.flexFragmentReassemblyEnabled=true;
        fixtureClockMs=12000;
        transmit(0,1916,0,0,variant!=6);
        transmit(1,1917,0,0);
        Require(displayedMessages==std::vector<std::string>{"SYNTHETIC FLEX COMPLETE"},"Initial signed chain missing");
        if (variant==7) phase_A.correctedTwice[4]=true;
        const unsigned prefix=variant==9?0u:1u;
        const unsigned tail=variant==10?0u:2u;
        transmit(0,1919,prefix,tail,variant!=4);
        phase_A.correctedTwice[4]=false;
        if (variant==8) fixtureClockMs+=5000;
        if (variant==11) transmit(0,1919,3,2);
        if (variant==12) transmit(1,1920,0,0);
        transmit(1,variant==3?1921:1920,prefix,variant==1?0:variant==2?1:tail,variant!=5);
        if (!variant) {
            Require(displayedMessages==std::vector<std::string>{"SYNTHETIC FLEX COMPLETE","TYNTHETIC FLEX EOMPLETE"},
                "A second independently signed FLEX pair reusing the same number was lost");
            for (unsigned generation:{0u,1u}) {
                transmit(0,3,generation,2*generation);
                transmit(1,4,generation,2*generation);
            }
            Require(displayedMessages.size()==2,"Rapid reuse allowed a completed pair to be replayed");
        } else Require(displayedMessages.size()==1,"Unverified, late, mixed or overlapping pair escaped quarantine");
        Require(g_flexFragmentReassembler.DrainAll().empty() && !incompleteRows,"Recheck leaked a split copy");
    }
    unsigned crossed=0, lost=0, orphaned=0;
    for (unsigned delay:{0u,1u,1000u,1875u,1876u}) for (bool tick:{false,true}) for (bool repeated:{false,true}) {
        ResetFixture(5);
        Profile.flexFragmentReassemblyEnabled=true;
        fixtureClockMs=1000;
        transmit(0,1791,0,0);
        transmit(1,1792,0,0);
        fixtureClockMs=1000+pdw::flex::FragmentWindowMs+delay;
        transmit(0,1919,1,2);
        if (repeated) {
            fixtureClockMs-=1875;
            transmit(0,1919,1,2);
        }
        if (tick) Require(g_flexFragmentReassembler.DrainExpired(fixtureClockMs).empty(),
            "The service tick released part of a pending pair");
        transmit(1,1920,1,2);
        if (displayedMessages==std::vector<std::string>{"SYNTHETIC FLEX COMPLETE","TYNTHETIC FLEX EOMPLETE"}) ++crossed;
        else ++lost;
        if (!g_flexFragmentReassembler.DrainAll().empty() || incompleteRows) ++orphaned;
    }
    std::cout<<"Number reuse across expiry: "<<crossed<<" exact, "<<lost<<" lost, "<<orphaned<<" split"<<std::endl;
    Require(crossed==20 && !lost && !orphaned,"A verified pair broke when earlier replay history expired or its start repeated");
    unsigned accepted=0, withheld=0;
    for (unsigned prefix=0;prefix<8;++prefix) for (unsigned expected=0;expected<32;++expected)
    for (unsigned received=0;received<32;++received) {
        ResetFixture(5);
        Profile.flexFragmentReassemblyEnabled=true;
        fixtureClockMs=1000;
        transmit(0,0,0,0);
        transmit(1,1,0,0);
        transmit(0,2,prefix,expected);
        transmit(1,3,prefix,received);
        std::vector<std::string> rows{"SYNTHETIC FLEX COMPLETE"};
        if (prefix && expected && expected==received) {
            rows.push_back(std::string(1,static_cast<char>('S'+prefix))+"YNTHETIC FLEX "+
                static_cast<char>('C'+received)+"OMPLETE");
            ++accepted;
        } else ++withheld;
        Require(displayedMessages==rows && !incompleteRows && !g_flexFragmentReassembler.ActiveCount(),
            "Repeated-number matrix lost a distinct pair or accepted an ambiguous combination");
    }
    std::cout<<"Rapid number reuse: "<<accepted<<" exact, "<<withheld<<" withheld, 0 incorrect"<<std::endl;
    unsigned interleaved=0, rejected=0;
    for (const unsigned first:{0u,126u,1918u,1919u}) for (unsigned fault=0;fault<=12;++fault) {
        ResetFixture(5);
        Profile.flexFragmentReassemblyEnabled=true;
        fixtureClockMs=1000;
        const auto intervening=[](unsigned ordinal,unsigned error) {
            flexContinuity.Begin(false);
            flexContinuity.Information((ordinal/128)%15,ordinal%128,error!=2);
            flexContinuity.ConfirmBlock(error!=3,error!=5);
            if (error==4) flexContinuity.RestoredLayout();
        };
        transmit(0,first,0,0);
        if (fault==12) flexContinuity=pdw::flex::FrameContinuity();
        if (fault!=1) intervening(first+(fault==8?5:1),fault);
        if (fault==11) intervening(first+1,0);
        fixtureClockMs=fault==6?5001:4750;
        transmit(1,first+2,0,0,fault!=7);
        transmit(0,first+3,1,2);
        if (fault==9) {
            intervening(first+4,0);
            fixtureClockMs+=1875;
        }
        transmit(1,first+(fault==9?5:4),1,fault==10?0:2);
        Require(!incompleteRows && !g_flexFragmentReassembler.ActiveCount() && !displayedMessages.empty() &&
            displayedMessages.front()=="SYNTHETIC FLEX COMPLETE","Interleaved original or pending state changed");
        if (fault) {
            Require(displayedMessages.size()==1,"Unverified history or non-adjacent new pair escaped replay suppression");
            ++rejected;
        } else if (displayedMessages==std::vector<std::string>{"SYNTHETIC FLEX COMPLETE","TYNTHETIC FLEX EOMPLETE"}) {
            transmit(0,first+5,1,2);
            transmit(1,first+6,1,2);
            Require(displayedMessages.size()==2 && !g_flexFragmentReassembler.ActiveCount(),"Repeated pair escaped quarantine");
            ++interleaved;
        }
    }
    std::cout<<"Interleaved history: "<<interleaved<<" exact, "<<rejected<<" withheld"<<std::endl;
    Require(interleaved==4 && rejected==48,"One intervening verified frame in the earlier pair hid a later message");
    nativeSplitFixture=fragmentFixture=messageFixture=signatureFixture=false;
}
void CheckConsecutiveSplitFrames() {
    messageFixture=true;
    fragmentFixture=true;
    nativeSplitFixture=true;
    const auto transmit=[](int part, unsigned cycle, unsigned frame, int damage, int shift, bool badInfo) {
        for (int symbol:AdjacentFrame(part,cycle,frame,damage,shift,badInfo)) frame_flex(static_cast<char>(symbol));
    };
    for (int variant=0;variant<12;++variant) {
        ResetFixture(5);
        compareFixture=false;
        Profile.flexFragmentReassemblyEnabled=true;
        const bool wrap=variant==2;
        transmit(0,wrap?14u:2u,wrap?127u:24u,0,0,false);
        Require(displayedMessages.empty() && headers==1 && g_flexFragmentReassembler.ActiveCount()==1,
            "The first radio frame must remain pending until its continuation");
        if (variant==8) Profile.flex_1600=false;
        if (variant==9) flex_reset();
        if (variant==10) flexContinuity.ConfirmBlock(false,true);
        if (variant==11) flexContinuity.ConfirmBlock(true,false);
        const int damage=variant==0?0:variant==2?6:variant==7?7:3;
        transmit(1,wrap?0u:2u,wrap?0u:variant==4?26u:25u,damage,variant==5?9:variant==3?1:0,variant==6);
        if (variant<=3) {
            Require(headers==2 && displayedMessages.size()==1 && displayedMessages.front()=="SYNTHETIC FLEX COMPLETE",
                "Adjacent valid frame information must rescue a damaged continuation sync without splitting the message");
        } else {
            Require(headers==1 && displayedMessages.empty() && !bFlexActive,
                "Wrong frame, cadence, parity, damage, mode, reset or invalid block must prevent recovery");
        }
    }
    nativeSplitFixture=false;
    fragmentFixture=false;
    messageFixture=false;
}
void CheckStreamBoundaries() {
    unsigned failures=0;
    const auto expect=[&](bool passed,const char* description) {
        std::cout<<(passed?"PASS: ":"FAIL: ")<<description<<'\n';
        if (!passed) ++failures;
    };
    ResetFixture(5);
    Feed(std::vector<float>(64,0.0f)); Feed(std::vector<float>(47,0.0f));
    expect(WatchCtr==-1,"Silence across callbacks must not start the symbol clock");
    ResetFixture(5); WatchCtr=0; pocbit=1; pocsag.lastInput=-2;
    Feed(std::vector<float>(1,0.0f));
    expect(pocsag.lastInput==-1,"POCSAG lock expiry must reset framing, not inject a data bit");
    const auto symbols=Symbols(false,false,false);
    for (unsigned cut:{257u,264u,288u,319u}) {
        ResetFixture(5);
        for (size_t index=0;index<cut;++index) frame_flex(static_cast<char>(symbols[index]));
        flex_reset(); Reset_ATB();
        for (size_t index=cut;index<320;++index) frame_flex(static_cast<char>(symbols[index]));
        expect(!bFlexActive,"A FLEX header straddling a stream reset must be rejected");
        for (size_t index=0;index<320;++index) frame_flex(static_cast<char>(symbols[index]));
        expect(bFlexActive,"A fresh complete header must reacquire after a gap");
    }
    ResetFixture(5); const bool initialPolarity=Profile.invert;
    for (unsigned word:{0xEDCBu,0x5939u,0x5555u,0x1234u})
        for (int bit=15;bit>=0;--bit) frame_flex((word>>bit)&1?0:3);
    expect(!bFlexActive && Profile.invert==initialPolarity,"An unsupported inverted header must not change receiver polarity");
    ResetFixture(5);
    for (unsigned word:{0u,0xA6C6u,0xAAAAu,0xFFFFu})
        for (int bit=15;bit>=0;--bit) frame_flex((word>>bit)&1?0:3);
    expect(!bFlexActive,"An unused zero sync table entry must not start a ReFLEX frame");
    for (unsigned damage:{0u,1u,2u,3u}) {
        auto headerSymbols=Symbols(false,false,false);
        ResetFixture(5); compareFixture=false;
        const unsigned information=0x12010+damage*0x310;
        auto bits=Codeword(information);
        for (unsigned position=0;position<damage;++position) bits[4+position*5]^=1;
        for (size_t index=0;index<bits.size();++index) headerSymbols[336+index]=bits[index]?0:3;
        for (size_t index=0;index<380;++index) frame_flex(static_cast<char>(headerSymbols[index]));
        if (damage<3) expect(headers==1 && iCurrentCycle==static_cast<int>(((~information)>>4)&15) &&
            iCurrentFrame==static_cast<int>(((~information)>>8)&127), "Correctable FLEX frame information must not repeat a previous cycle/frame");
        else expect(headers==0 && iCurrentCycle==99 && iCurrentFrame==999,"Uncorrectable FLEX information must mark the cycle/frame unknown");
    }
    // Cross-service message isolation regressions (synthetic data only):
    {
        // Case 1: Stale message_buffer / non-zero iMessageIndex left before a multi-address
        // FLEX-1600 frame must NEVER prepend Service-A text onto Service-B's capcodes.
        ResetFixture(5); compareFixture=false; messageFixture=true;
        const std::string staleServiceA="SYNTHETIC SERVICE A PRIOR INCIDENT PAYLOAD WITHOUT SEPARATOR";
        std::memcpy(message_buffer,staleServiceA.data(),staleServiceA.size());
        iMessageIndex=static_cast<int>(staleServiceA.size());
        const std::string cleanServiceB="SYNTHETIC SERVICE B TRANSFER PAYLOAD";
        std::array<unsigned,88> twoAddrFrame; twoAddrFrame.fill(0x1fffffu);
        twoAddrFrame[0]=WithChecksum(3u<<10); // asa=1, vsa=3 -> 2 short addresses (words 1..2), vectors at words 3..4
        twoAddrFrame[1]=32768+1110001;
        twoAddrFrame[2]=32768+1110002;
        int w=5;
        twoAddrFrame[w++]=3u<<11;
        twoAddrFrame[w]=0;
        for (int shift=7;shift<=14;shift+=7) twoAddrFrame[w]|=static_cast<unsigned>(cleanServiceB[shift==7?0:1])<<shift;
        ++w;
        size_t pos=2;
        while (pos<cleanServiceB.size()) {
            twoAddrFrame[w]=0;
            for (int shift=0;shift<=14;shift+=7)
                twoAddrFrame[w]|=static_cast<unsigned>(pos<cleanServiceB.size()?cleanServiceB[pos++]:3)<<shift;
            ++w;
        }
        const unsigned sharedVec=WithChecksum((MODE_ALPHA<<4)|(5u<<7)|(static_cast<unsigned>(w-5)<<14));
        twoAddrFrame[3]=sharedVec;
        twoAddrFrame[4]=sharedVec;
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(twoAddrFrame[idx]);
        phase_A.showframe(1,3);
        expect(displayedMessages.size()==2 && displayedMessages[0]==cleanServiceB &&
            displayedMessages[1]==cleanServiceB && iMessageIndex==0 && message_buffer[0]==0,
            "Stale message buffer must never concatenate onto subsequent multi-address service messages");

        // Case 2: Adjacent messages in the same FLEX frame separated by ETX (0x03) where
        // Service-A's vector length overshoots into Service-B's words must stop at ETX.
        ResetFixture(5); compareFixture=false; messageFixture=true;
        const std::string msgA="SYNTHETIC FIRE DISPATCH END";
        const std::string msgB="SYNTHETIC AMBULANCE TRANSFER";
        std::array<unsigned,88> adjFrame; adjFrame.fill(0x1fffffu);
        adjFrame[0]=WithChecksum(3u<<10);
        adjFrame[1]=32768+2220001;
        adjFrame[2]=32768+2220002;
        int wAStart=5, wCursor=wAStart;
        adjFrame[wCursor++]=3u<<11;
        adjFrame[wCursor]=(static_cast<unsigned>(msgA[0])<<7)|(static_cast<unsigned>(msgA[1])<<14);
        ++wCursor;
        size_t posA=2;
        while (posA<msgA.size()) {
            adjFrame[wCursor]=0;
            for (int shift=0;shift<=14;shift+=7)
                adjFrame[wCursor]|=static_cast<unsigned>(posA<msgA.size()?msgA[posA++]:3)<<shift;
            ++wCursor;
        }
        // Ensure explicit ETX terminator word if msgA ended on an exact 3-char boundary
        adjFrame[wCursor++]=0x03u|(0x03u<<7)|(0x03u<<14);
        const int wBStart=wCursor;
        adjFrame[wCursor++]=3u<<11;
        adjFrame[wCursor]=(static_cast<unsigned>(msgB[0])<<7)|(static_cast<unsigned>(msgB[1])<<14);
        ++wCursor;
        size_t posB=2;
        while (posB<msgB.size()) {
            adjFrame[wCursor]=0;
            for (int shift=0;shift<=14;shift+=7)
                adjFrame[wCursor]|=static_cast<unsigned>(posB<msgB.size()?msgB[posB++]:3)<<shift;
            ++wCursor;
        }
        // Intentionally overshoot Service-A's vector length right across Service-B!
        adjFrame[3]=WithChecksum((MODE_ALPHA<<4)|(static_cast<unsigned>(wAStart)<<7)|
            (static_cast<unsigned>(wCursor-wAStart)<<14));
        adjFrame[4]=WithChecksum((MODE_ALPHA<<4)|(static_cast<unsigned>(wBStart)<<7)|
            (static_cast<unsigned>(wCursor-wBStart)<<14));
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(adjFrame[idx]);
        phase_A.showframe(1,3);
        expect(displayedMessages.size()==2 && displayedMessages[0]==msgA && displayedMessages[1]==msgB,
            "Overshooting FLEX alpha vector must terminate cleanly at ETX without cross-service concatenation");

        // Case 3: Frame 1 populates high words of phase_A.frame[], followed by Frame 2 block 0
        // and an early idle block -> blknum==0 zeroing + vector bounds prevent stale word bleed.
        ResetFixture(5); compareFixture=false; messageFixture=true;
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=0x102030l;
        std::array<unsigned,88> shortFrame2; shortFrame2.fill(0x1fffffu);
        const auto cleanF2=MessageFrame(0);
        for (int idx=0;idx<16;++idx) shortFrame2[idx]=cleanF2[idx];
        for (int blk=0;blk<3;++blk) {
            for (int wIdx=0;wIdx<8;++wIdx) {
                const Word cw=Codeword(shortFrame2[blk*8+wIdx]^0x1fffffu);
                for (int b=0;b<32;++b) phase_A.block[b*8+wIdx]=static_cast<char>(cw[b]);
            }
            flex_blk=11-blk;
            phase_A.showblock(blk);
            if (flex_blk==1) break;
        }
        expect(displayedMessages.size()==1 && displayedMessages[0]==FixtureText(0),
            "Block-0 frame zeroing and bNoMoreData vector check prevent prior-frame word bleed");

        // Uncorrectable short address word with low bits in long-address range
        // must not swallow a valid neighbouring short address in the same frame.
        ResetFixture(5); compareFixture=false; displayedMessages.clear();
        std::memset(phase_A.frame,0,sizeof(phase_A.frame));
        const auto validNeighbor=MessageFrame(1);
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(validNeighbor[idx]);
        // Two addresses at slots 1..2, vectors at slots 3..4, message words shifted by +2 (slots 5..)
        phase_A.frame[0]=static_cast<long>(WithChecksum(3u<<10)); // vsa=3, asa=1 -> 2 addresses
        phase_A.frame[1]=0x400000l | 0x000123l; // uncorrectable short address landing in < 0x008001!
        phase_A.frame[2]=static_cast<long>(validNeighbor[1]); // valid short address
        phase_A.frame[3]=0x400000l | 0x012345l; // uncorrectable vector for slot 1
        const unsigned origLen=(validNeighbor[2]>>14)&0x7fu;
        phase_A.frame[4]=static_cast<long>(WithChecksum((MODE_ALPHA<<4)|(5u<<7)|(origLen<<14)));
        for (int idx=85;idx>=3;--idx) phase_A.frame[idx+2]=static_cast<long>(validNeighbor[idx]);
        phase='A';
        phase_A.showframe(1,3);
        expect(displayedMessages.size()==1 && displayedMessages[0]==FixtureText(1),
            "Uncorrectable short address must not masquerade as long address and swallow neighbour");

        ResetFixture(5); compareFixture=false; messageFixture=true;
        phase_A.frame[0]=WithChecksum(3u<<10);
        phase_A.frame[1]=123;
        phase_A.frame[2]=0x1ffffe;
        phase_A.frame[3]=WithChecksum((MODE_ALPHA<<4)|(86u<<7)|(3u<<14));
        phase_A.frame[4]=3u<<11;
        phase_A.frame[86]=('F'<<7)|('R'<<14);
        phase_A.frame[87]='A'|('M'<<7)|('E'<<14);
        phase_A.showframe(1,3);
        expect(displayedMessages.size()==1 && displayedMessages.front()=="FRAME",
            "A long address with a header in the vector must retain the final three characters at word 87");
        ResetFixture(5); compareFixture=false; messageFixture=true; Profile.shownumeric=true;
        phase_A.frame[0]=WithChecksum(2u<<10);
        phase_A.frame[1]=32768+123456;
        phase_A.frame[2]=WithChecksum((MODE_STNUM<<4)|(87u<<7));
        phase_A.frame[87]=0x4321u<<2;
        phase_A.showframe(1,2);
        expect(displayedMessages.size()==1 && displayedMessages.front()=="1234",
            "A short numeric message in the last frame word must be decoded");

        // Case 4: Multi-fragment FLEX page with reassembly enabled holds Fragment 1
        // and emits ONLY the single assembled message (zero split fragments).
        ResetFixture(5); compareFixture=false; messageFixture=true; fragmentFixture=true;
        Profile.flexFragmentReassemblyEnabled=true;
        fixtureClockMs=5000;
        auto packAlphaFrame = [](std::uint32_t addr, unsigned fragNum, bool cont,
            unsigned msgNum, const std::string& txt, bool corruptHeader=false, bool corruptTailAfterEtx=false) {
            std::array<unsigned,88> fr; fr.fill(0x1fffffu);
            fr[0]=WithChecksum(2u<<10);
            fr[1]=32768u+addr;
            int w=3;
            unsigned hdr=((fragNum&3u)<<11)|((cont?1u:0u)<<10)|((msgNum&0x3fu)<<13);
            fr[w++]=corruptHeader ? (0x400000u|0x001000u) : hdr; // corruptHeader sets F=2 if unchecked!
            size_t p=0;
            if (fragNum==3u && !corruptHeader) {
                fr[w]=0x5Au; // synthetic 7-bit signature in bits 0..6
                for (int sh=7;sh<=14;sh+=7) fr[w]|=static_cast<unsigned>(p<txt.size()?txt[p++]:3)<<sh;
                ++w;
            } else if (corruptHeader) {
                fr[w]=0x5Au; // standalone signature must STILL be skipped even when header has bit errors!
                for (int sh=7;sh<=14;sh+=7) fr[w]|=static_cast<unsigned>(p<txt.size()?txt[p++]:3)<<sh;
                ++w;
            }
            while (p<txt.size()) {
                fr[w]=0;
                for (int sh=0;sh<=14;sh+=7) fr[w]|=static_cast<unsigned>(p<txt.size()?txt[p++]:3)<<sh;
                ++w;
            }
            if (corruptTailAfterEtx && w>4) {
                // Append uncorrectable tail word containing ETX in low 7 bits followed by garbage in upper 14 bits
                fr[w++]=0x400000u | 0x03u | (static_cast<unsigned>('`')<<7) | (static_cast<unsigned>('Z')<<14);
            }
            fr[2]=WithChecksum((MODE_ALPHA<<4)|(3u<<7)|(static_cast<unsigned>(w-3)<<14));
            return fr;
        };
        const auto frag1=packAlphaFrame(3330001,3,true,21,"SYNTHETIC PART ONE ");
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(frag1[idx]);
        phase='A'; phase_A.showframe(1,2);
        expect(displayedMessages.empty(),
            "Buffered FLEX start fragment must be held instead of emitted as a split partial message");
        fixtureClockMs=243125;
        const auto frag2=packAlphaFrame(3330001,0,false,21,"AND PART TWO COMPLETE");
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(frag2[idx]);
        phase='A'; phase_A.showframe(1,2);
        expect(displayedMessages.size()==1 &&
            displayedMessages[0]=="SYNTHETIC PART ONE AND PART TWO COMPLETE",
            "Completed FLEX fragment chain must emit only one assembled message");

        displayedMessages.clear(); g_flexFragmentReassembler.Reset();
        auto secureStart=packAlphaFrame(313131,0,true,18,"SECURE ");
        secureStart[3]|=3u<<11;
        auto secureEnd=packAlphaFrame(313131,0,false,18,"END");
        for (auto* segment : {&secureStart,&secureEnd}) {
            (*segment)[2]=WithChecksum(((*segment)[2]&0x1fff80u)|(MODE_SECURE<<4));
            for (int index=0;index<88;++index) phase_A.frame[index]=static_cast<long>((*segment)[index]);
            phase_A.showframe(1,2);
            fixtureClockMs+=1875;
        }
        expect(displayedMessages.size()==1 && displayedMessages[0]=="SECURE END",
            "A secure start has no alpha signature; retain its first payload byte");
        displayedMessages.clear(); g_flexFragmentReassembler.Reset();
        const auto multiStart=packAlphaFrame(313131,3,true,17,"SYNTHETIC START ");
        const auto multiEnd=packAlphaFrame(313131,0,false,17,"SYNTHETIC END");
        const auto wordCount=(multiStart[2]>>14)&0x7fu;
        phase_A.frame[0]=WithChecksum(3u<<10);
        phase_A.frame[1]=multiStart[1];
        phase_A.frame[2]=0x400000L|0x12345L;
        phase_A.frame[3]=WithChecksum((MODE_ALPHA<<4)|(5u<<7)|(wordCount<<14));
        phase_A.frame[4]=0x400000L;
        for (unsigned index=0;index<wordCount;++index) phase_A.frame[5+index]=multiStart[3+index];
        phase_A.showframe(1,3);
        expect(displayedMessages.empty(),"Damaged neighbour cannot invalidate a valid short-address start");
        fixtureClockMs+=1875;
        for (int index=0;index<88;++index) phase_A.frame[index]=multiEnd[index];
        phase_A.showframe(1,2);
        expect(displayedMessages.size()==1 && displayedMessages[0]=="SYNTHETIC START SYNTHETIC END",
            "A valid short-address chain next to an uncorrectable address must join exactly once");
        phase_A.show_address(0x123,0x400000L,true);
        expect(std::strchr(Current_MSG[MSG_CAPCODE],'?')!=nullptr,
            "A damaged second word must still invalidate a long address");

        // Case 5: Damaged fragmentHeader on Fragment 1 followed within 6s by clean F=0
        // continuation for the same capcode recovers and assembles without byte-0 signature Mojibake.
        displayedMessages.clear(); g_flexFragmentReassembler.Reset();
        fixtureClockMs=10000;
        const auto dmgStart=packAlphaFrame(3330002,3,true,22,"SYNTHETIC DAMAGED START ",true,false);
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(dmgStart[idx]);
        phase='A'; phase_A.showframe(1,2);
        expect(displayedMessages.empty() && std::string(Current_MSG[MSG_BITRATE])=="1600",
            "Damaged header candidate must skip signature byte, preserve 1600 bitrate, and hold briefly for F=0");
        fixtureClockMs=11875;
        const auto cleanCont=packAlphaFrame(3330002,0,false,22,"RECOVERED CONTINUATION");
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(cleanCont[idx]);
        phase='A'; phase_A.showframe(1,2);
        expect(displayedMessages.size()==1 &&
            displayedMessages[0]=="SYNTHETIC DAMAGED START RECOVERED CONTINUATION",
            "Clean F=0 continuation must adopt and assemble a damaged-header start for the same capcode");

        // Case 6: Uncorrectable final codeword containing ETX must stop at ETX without trailing garbage.
        displayedMessages.clear(); g_flexFragmentReassembler.Reset();
        Profile.flexFragmentReassemblyEnabled=false;
        const auto tailCorrupt=packAlphaFrame(3330003,3,false,0,"SYNTHETIC CLEAN BODY",false,true);
        for (int idx=0;idx<88;++idx) phase_A.frame[idx]=static_cast<long>(tailCorrupt[idx]);
        phase='A'; phase_A.showframe(1,2);
        expect(displayedMessages.size()==1 && displayedMessages[0]=="SYNTHETIC CLEAN BODY",
            "Uncorrectable tail codeword with ETX must not append post-ETX garbage bytes");

        fragmentFixture=false;
        messageFixture=false;
    }
    Require(failures==0,"Stream boundary regressions");
}
int main(int argc,char** argv) {
    try {
        const bool reused=argc==3 && std::string(argv[1])=="--write-reused-iq";
        const bool filteredRepeat=argc==3 && std::string(argv[1])=="--write-filtered-repeat-iq";
        const bool pairedEnding=argc==3 && std::string(argv[1])=="--write-paired-ending-iq";
        mixedPageFixture=argc==3 && std::string(argv[1])=="--write-mixed-iq";
        const bool delivered=mixedPageFixture || (argc==3 && std::string(argv[1])=="--write-delivered-iq");
        signatureFixture=delivered || reused || filteredRepeat || pairedEnding || (argc==3 && std::string(argv[1])=="--write-signature-iq");
        const bool adjacent=signatureFixture || (argc==3 && std::string(argv[1])=="--write-continuity-iq");
        nativeSplitFixture=adjacent || (argc==3 && std::string(argv[1])=="--write-split-iq");
        if (nativeSplitFixture || (argc==3 && std::string(argv[1])=="--write-native-iq")) {
            messageFixture=true;
            const auto iq=(reused || filteredRepeat)?RepeatedMessageIq(filteredRepeat):adjacent?AdjacentIq(pairedEnding,delivered):Iq(true,true,0);
            std::ofstream output(argv[2],std::ios::binary);
            output.write(reinterpret_cast<const char*>(iq.data()),static_cast<std::streamsize>(iq.size()));
            output.close();
            return output?0:1;
        }
        if (argc==2 && std::string(argv[1])=="--stream-boundaries") { CheckStreamBoundaries(); return 0; }
        if (argc==2 && std::string(argv[1])=="--shared-layout") {
            CheckBlockLayoutOrder(); CheckCompetingVectors(); CheckSharedBlockDelivery(); CheckSignedAddressBoundary();
            CheckBlockLayoutMatrix(false); CheckBlockLayoutMatrix(true); return 0;
        }
        if (argc==2 && std::string(argv[1])=="--paired-endings") { CheckEndingPairs(); return 0; }
        if (argc==2 && std::string(argv[1])=="--fragment-integrity") { CheckDamagedFragmentWords(); return 0; }
        if (argc==2 && std::string(argv[1])=="--consecutive-frames") {
            CheckConsecutiveSplitFrames(); CheckIsolatedSplitFrames(); CheckSplitAccuracy(); CheckDamagedFrameInformation(); CheckRapidReuse(); return 0;
        }
        messageFixture=true;
        std::cout<<"FLEX 1600 two-level payload with bounded edge jitter"<<std::endl;
        Replay(Iq(false,false,9),5,997);
        Require(displayedMessages.size()==1 && displayedMessages[0]==FixtureText(0),
            "Edge jitter corrupted the synthetic message");
        // Exercise the retained local-input timing and the RTL-TCP route,
        // as well as direct RTL-SDR used by the main matrix below.
        for (int kind : {0,2}) {
            g_modernCaptureKind=kind;
            for (bool fast:{false,true}) for (bool four:{false,true})
                Replay(Iq(four,fast,0),5,32768);
        }
        g_modernCaptureKind=3;
        messageFixture=false;
        CheckRejectedSync();
        CheckBch(); unsigned cases=0;
        for (bool fast:{false,true}) for (bool four:{false,true}) {
            const auto symbols=Symbols(four,fast,false); ResetFixture(5);
            for (int symbol:symbols) frame_flex(static_cast<char>(symbol));
            CheckResult(true);
            for (int scenario=0;scenario<9;++scenario) {
                std::cout<<"FLEX "<<(fast?3200:1600)<<" sps "<<(four?4:2)
                    <<" levels scenario "<<scenario<<std::endl;
                const auto iq=Iq(four,fast,scenario);
                Replay(iq,5,scenario==8?997:32768); ++cases;
                if (!scenario) { Replay(iq,0,32768); ++cases; }
            }
        }
        messageFixture=true;
        unsigned messageCases=0;
        for (bool fast:{false,true}) for (bool four:{false,true}) for(int scenario=0;scenario<9;++scenario) {
          const auto iq=Iq(four,fast,scenario);
          for (unsigned bandwidth:{8000u,12000u,12500u}) {
            std::cout<<"Message fixture "<<(fast?3200:1600)<<" sps "<<(four?4:2)
                <<" levels scenario "<<scenario<<" bandwidth "<<bandwidth<<std::endl;
            Replay(iq,5,scenario==8?997:32768,bandwidth);
            size_t message=0;
            for (int p=0;p<4;++p) {
                if ((p%2 && !four) || (p>=2 && !fast)) continue;
                Require(message<displayedMessages.size(), "Missing formatted synthetic message");
                Require(displayedMessages[message]==FixtureText(p), "Synthetic message text is garbled");
                Require(displayedModes[message]==std::string("FLEX-")+char('A'+p), "Message phase mismatch");
                ++message;
            }
            Require(message==displayedMessages.size(), "Unexpected formatted message");
            ++messageCases;
          }
        }
        for (unsigned rate:{44100u,96000u}) for (bool fast:{false,true}) for (bool four:{false,true}) {
            Replay(Iq(four,fast,8),5,997,12500,rate);
            size_t message=0;
            for (int phaseIndex=0;phaseIndex<4;++phaseIndex) {
                if ((phaseIndex%2 && !four) || (phaseIndex>=2 && !fast)) continue;
                Require(message<displayedMessages.size() && displayedMessages[message++]==FixtureText(phaseIndex),
                    "Rate-adapted message must match the transmitted text");
            }
            Require(message==displayedMessages.size(),"Unexpected rate-adapted row");
            ++messageCases;
        }
        for (int impairedScenario : {10, 11, 12})
        for (bool fast:{false,true}) for (bool four:{false,true}) {
            std::cout<<"Impaired RF fixture scenario "<<impairedScenario<<" "<<(fast?3200:1600)<<" sps "<<(four?4:2)
                <<" levels"<<std::endl;
            ResetFixture(5);
            pdw::signal::RtlSignalConditioner conditioner(1024000,48000,12500);
            pdw::signal::DecoderAudioAdapter adapter;
            std::vector<float> audio,reference;
            const auto iq=Iq(four,fast,impairedScenario);
            size_t serviceSamples=0;
            for (size_t start=0;start<iq.size();start+=32768) {
                conditioner.ProcessUnsignedIq(iq.data()+start,(std::min)(size_t(32768),iq.size()-start),audio);
                if (audio.empty()) continue;
                bool reset=false; adapter.Process(audio.data(),audio.size(),48000,false,reference,reset);
                if (reset) Reset_ATB();
                Feed(reference);
                serviceSamples+=audio.size();
                while (serviceSamples>=4800) {
                    serviceSamples-=4800;
                    if (flex_timer && !--flex_timer && !pocbit) { BaudRate=1600; config_index=INDEX1600; }
                }
            }
            CheckResult(impairedScenario == 10);
            size_t message=0;
            for (int phaseIndex=0;phaseIndex<4;++phaseIndex) {
                if ((phaseIndex%2 && !four) || (phaseIndex>=2 && !fast)) continue;
                Require(message<displayedMessages.size() && displayedMessages[message++]==FixtureText(phaseIndex),
                    "Impaired RF fixture must recover the exact text");
            }
            Require(message==displayedMessages.size(),"Unexpected impaired-fixture row");
            ++messageCases;
        }
        // Regression: 256 kHz low-USB-rate FLEX-1600 IQ with deep anti-phase simulcast
        // envelope nulls hitting alternating Sync-1 transitions must stay locked and clean.
        {
            std::cout<<"Impaired 256 kHz simulcast-null Sync-1 fixture 1600 sps 2 levels"<<std::endl;
            ResetFixture(5);
            const auto symbols=Symbols(false,false,true);
            std::vector<unsigned char> iq256;
            double angle=0.0, nextSample=0.0;
            const double deviation[]={4500,1500,-1500,-4500};
            for (size_t s=0;s<symbols.size();++s) {
                nextSample+=160.0; // 256000 / 1600 = 160 IQ samples per symbol
                while (iq256.size()/2<static_cast<size_t>(nextSample)) {
                    const size_t n=iq256.size()/2;
                    angle+=2*3.14159265358979323846*deviation[symbols[s]]/256000.0;
                    // Two-tower simulcast interference (6 Hz carrier offset, 0.96 ratio)
                    // producing genuine anti-phase nulls and +/-48 kHz phase clicks right
                    // across the alternating Sync-1 header and payload blocks.
                    const double beat=2*3.14159265358979323846*6.0*n/256000.0;
                    const double re=0.10*std::cos(angle)+0.096*std::cos(angle+beat);
                    const double im=0.10*std::sin(angle)+0.096*std::sin(angle+beat);
                    iq256.push_back(Quantize(re));
                    iq256.push_back(Quantize(im));
                }
            }
            pdw::signal::RtlSignalConditioner conditioner(256000,48000,16000);
            pdw::signal::DecoderAudioAdapter adapter;
            std::vector<float> audio,reference;
            for (size_t start=0;start<iq256.size();start+=65536) {
                conditioner.ProcessUnsignedIq(iq256.data()+start,(std::min)(size_t(65536),iq256.size()-start),audio);
                if (audio.empty()) continue;
                bool reset=false; adapter.Process(audio.data(),audio.size(),48000,false,reference,reset);
                if (reset) Reset_ATB();
                Feed(reference);
            }
            CheckResult(false);
            Require(displayedMessages.size()==1 && displayedMessages[0]==FixtureText(0),
                "256 kHz FLEX-1600 IQ under deep simulcast nulls must retain Sync-1 and exact text");
            ++messageCases;
        }
        // Regression: back-to-back 256 kHz FLEX-1600 frames during busy periods where
        // Frame 1 ends early (bNoMoreData) followed by ~1.4 s of constant 0x1fffff idle
        // fill + AWGN + slow 0.75 Hz simulcast anti-phase fading hitting Frame 2's Sync-1.
        // Previously rfNoiseFloor_ climbed into the steady carrier within ~0.30 s (disabling
        // null suppression) and AdaptiveSlicer collapsed its opposite rail onto the noisy
        // idle fill, dropping Frame 2 and splitting multi-frame pager messages in half.
        {
            std::cout<<"Impaired back-to-back 256 kHz idle-fill + slow-simulcast fixture"<<std::endl;
            ResetFixture(5); compareFixture=false; messageFixture=true;
            auto buildIdleFillFrame = [](int phaseSeed, bool addLeadPreamble) {
                std::vector<int> syms;
                auto bit=[&](int b) { syms.push_back(b?0:3); };
                for (unsigned i=0;i<(addLeadPreamble?128u:32u);++i) bit(i&1);
                const unsigned header=syncs[0];
                for (unsigned word : {header,0xA6C6u,0xAAAAu,header^0xffffu})
                    for (int b=15;b>=0;--b) bit((word>>b)&1);
                for (unsigned i=0;i<16;++i) bit(i&1);
                const Word fiw=Codeword(0x13579u + static_cast<unsigned>(phaseSeed)*0x100u);
                for (int b:fiw) bit(b);
                for (unsigned i=0;i<40;++i) bit(i&1);
                auto frameWords=MessageFrame(phaseSeed);
                // Replace words 16..87 with constant 0x1fffff idle fill so Frame 1
                // hits bNoMoreData at block 2 and transmits ~1.4 s of constant carrier.
                for (int idx=16;idx<88;++idx) frameWords[idx]=0x1fffffu;
                for (int blk=0;blk<11;++blk) {
                    Word words[8]={};
                    for (int w=0;w<8;++w) words[w]=Codeword(frameWords[blk*8+w]^0x1fffffu);
                    for (int b=0;b<32;++b) for (int w=0;w<8;++w) bit(words[w][b]);
                }
                return syms;
            };
            std::vector<int> combined=buildIdleFillFrame(0,true);
            const auto frame2=buildIdleFillFrame(1,false);
            combined.insert(combined.end(),frame2.begin(),frame2.end());
            for (unsigned i=0;i<64;++i) combined.push_back((i&1)?0:3);

            std::vector<unsigned char> iq256;
            iq256.reserve(combined.size()*320u);
            double angle=0.0, nextSample=0.0;
            const double deviation[]={4500,1500,-1500,-4500};
            std::mt19937 noiseRng(20261211u);
            std::normal_distribution<double> awgn(0.0,0.012);
            // Position a slow 0.75 Hz simulcast anti-phase null directly inside
            // Frame 2's Sync-1/BIW window (~2.0 s after burst start).
            const double beatHz=0.75;
            const double initialBeatPhase=3.14159265358979323846 -
                2.0*3.14159265358979323846*beatHz*2.02;
            for (size_t s=0;s<combined.size();++s) {
                nextSample+=160.0;
                while (iq256.size()/2<static_cast<size_t>(nextSample)) {
                    const size_t n=iq256.size()/2;
                    angle+=2*3.14159265358979323846*deviation[combined[s]]/256000.0;
                    const double beat=initialBeatPhase +
                        2*3.14159265358979323846*beatHz*static_cast<double>(n)/256000.0;
                    const double re=0.14*std::cos(angle)+0.134*std::cos(angle+beat)+awgn(noiseRng);
                    const double im=0.14*std::sin(angle)+0.134*std::sin(angle+beat)+awgn(noiseRng);
                    iq256.push_back(Quantize(re));
                    iq256.push_back(Quantize(im));
                }
            }
            pdw::signal::RtlSignalConditioner conditioner(256000,48000,16000);
            pdw::signal::DecoderAudioAdapter adapter;
            std::vector<float> audio,reference;
            for (size_t start=0;start<iq256.size();start+=65536) {
                conditioner.ProcessUnsignedIq(iq256.data()+start,(std::min)(size_t(65536),iq256.size()-start),audio);
                if (audio.empty()) continue;
                bool reset=false; adapter.Process(audio.data(),audio.size(),48000,false,reference,reset);
                if (reset) Reset_ATB();
                Feed(reference);
            }
            Require(displayedMessages.size()==2 &&
                displayedMessages[0]==FixtureText(0) &&
                displayedMessages[1]==FixtureText(1),
                "Back-to-back FLEX-1600 frames after idle fill and slow simulcast fade must both decode");
            ++messageCases;
        }
        std::cout<<"BCH exhaustive single/double-bit recovery and triple-bit rejection passed; "<<cases
            <<" FLEX IQ cases recovered every word in its expected phase without corrections.\n";
        std::cout<<messageCases<<" synthetic alphanumeric text cases matched exactly through IQ, acquisition, BCH and message formatting in all four modes.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr<<"FAILED: "<<error.what()<<'\n'; return 1;
    }
}
