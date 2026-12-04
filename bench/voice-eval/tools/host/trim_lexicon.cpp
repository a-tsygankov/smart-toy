// trim_lexicon DIR OUT.tsv : keep the lexicon lines whose pronunciation the unknown-word model does not reproduce (checked with word())
#include "dizione.h"
#include <fstream>
#include <iostream>
#include <sstream>
using namespace dizione;
static std::string rd(const std::string&p){std::ifstream f(p,std::ios::binary);std::stringstream s;s<<f.rdbuf();return s.str();}
static Data mk(const std::string&dir,const std::string&lex){Data d;d.lexicon=lex;d.align=rd(dir+"/align.json");d.g2p=rd(dir+"/g2p.json");d.homographs=rd(dir+"/homographs.json");d.g2p_weights=parse_npz(rd(dir+"/g2p.npz"));return d;}
int main(int c,char**v){
  std::string dir=v[1], full=rd(dir+"/lexicon.tsv");
  std::vector<std::string> lines; {std::stringstream s(full);std::string l;while(std::getline(s,l)) if(!l.empty()) lines.push_back(l);}
  Phonemizer F(mk(dir,full)), G(mk(dir,"zzzzqqx\tz\n"));
  std::vector<Str> words; std::vector<Phones> ref; std::vector<char> keep(lines.size(),0);
  size_t drop=0;
  for(size_t i=0;i<lines.size();i++){auto w=decode(lines[i].substr(0,lines[i].find('\t'))); words.push_back(w);
    Phones a; try{a=F.word(w).first;}catch(...){keep[i]=1;} ref.push_back(a);
    if(!keep[i]){ try{ if(!(G.word(w).first==a)) keep[i]=1; else drop++; }catch(...){keep[i]=1;} }
    if(i%20000==0) std::cerr<<i<<" dropped "<<drop<<"\n";}
  for(int pass=0;pass<5;pass++){
    std::string t; for(size_t i=0;i<lines.size();i++) if(keep[i]) t+=lines[i]+"\n";
    Phonemizer P(mk(dir,t)); size_t bad=0;
    for(size_t i=0;i<lines.size();i++){ if(keep[i]) continue; Phones b; try{b=P.word(words[i]).first;}catch(...){} if(!(b==ref[i])){keep[i]=1;bad++;} }
    std::cerr<<"pass "<<pass<<": restored "<<bad<<", lexicon "<<t.size()/1024<<" KB\n";
    if(!bad){ std::ofstream(v[2],std::ios::binary)<<t; return 0; }
  }
  return 1;}
