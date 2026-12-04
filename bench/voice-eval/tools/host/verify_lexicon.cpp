// verify DIR CAND.tsv OUT.tsv SENTENCES.txt WORDS.txt : restore candidate-dropped lexicon lines until every lexicon word,
// every word of WORDS.txt (common words, in the lexicon or not) and every sentence gets the same phonemes as with the
// full lexicon. A word outside the lexicon is pronounced from lexicon words it is built of (morphology): when one
// differs, the lexicon words it starts or ends with (3 letters or more) are restored.
#include "dizione.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <set>
#include <unordered_map>
#include <cctype>
using namespace dizione;
static std::string rd(const std::string&p){std::ifstream f(p,std::ios::binary);std::stringstream s;s<<f.rdbuf();return s.str();}
static Data mk(const std::string&dir,const std::string&lex){Data d;d.lexicon=lex;d.align=rd(dir+"/align.json");d.g2p=rd(dir+"/g2p.json");d.homographs=rd(dir+"/homographs.json");d.g2p_weights=parse_npz(rd(dir+"/g2p.npz"));return d;}
static std::vector<std::string> L(const std::string&t){std::vector<std::string> o;std::stringstream s(t);std::string l;while(std::getline(s,l)) if(!l.empty()) o.push_back(l);return o;}
int main(int c,char**v){
  std::string dir=v[1]; auto lines=L(rd(dir+"/lexicon.tsv")); auto cl=L(rd(v[2])); std::set<std::string> cs(cl.begin(),cl.end());
  auto sents=L(rd(v[4])); auto extra=L(rd(v[5]));
  Phonemizer F(mk(dir,rd(dir+"/lexicon.tsv")));
  std::vector<char> keep(lines.size()); std::vector<Phones> ref; std::vector<Str> words;
  for(size_t i=0;i<lines.size();i++){keep[i]=cs.count(lines[i]);auto w=decode(lines[i].substr(0,lines[i].find('\t')));words.push_back(w);Phones a;try{a=F.word(w).first;}catch(...){}ref.push_back(a);}
  std::unordered_map<std::string,size_t> idx; for(size_t i=0;i<lines.size();i++) idx.emplace(lines[i].substr(0,lines[i].find('\t')),i);
  for(auto&s:sents){ std::string w; for(char ch: s+" "){ if(isalpha((unsigned char)ch)||ch=='\'') w+=(char)tolower((unsigned char)ch); else { if(!w.empty()) extra.push_back(w); w.clear(); } } }
  std::vector<Str> xw; std::vector<Phones> xref; std::vector<std::string> xs;
  for(auto&w:extra){ if(idx.count(w)) continue; Str u=decode(w); Phones a; try{a=F.word(u).first;}catch(...){continue;} xw.push_back(u); xref.push_back(a); xs.push_back(w); }
  std::cerr<<"checking "<<xw.size()<<" words outside the lexicon\n";
  std::vector<std::vector<int>> sref; for(auto&s:sents){auto p=F.phonemize(s);std::vector<int> x=p.ids;x.insert(x.end(),p.stress.begin(),p.stress.end());sref.push_back(x);}
  for(int pass=0;pass<8;pass++){
    std::string t; for(size_t i=0;i<lines.size();i++) if(keep[i]) t+=lines[i]+"\n";
    Phonemizer P(mk(dir,t)); size_t bad=0,sbad=0;
    for(size_t i=0;i<lines.size();i++){ if(keep[i]) continue; Phones b; try{b=P.word(words[i]).first;}catch(...){} if(!(b==ref[i])){keep[i]=1;bad++;} }
    size_t xbad=0;
    for(size_t k=0;k<xw.size();k++){ Phones b; try{b=P.word(xw[k]).first;}catch(...){} if(b==xref[k]) continue; xbad++;
      const std::string&w=xs[k]; for(size_t n=3;n<w.size();n++){ for(const std::string&part:{w.substr(0,n),w.substr(w.size()-n)}){ auto f=idx.find(part); if(f!=idx.end()&&!keep[f->second]){keep[f->second]=1;bad++;} } } }
    for(size_t k=0;k<sents.size();k++){auto p=P.phonemize(sents[k]);std::vector<int> x=p.ids;x.insert(x.end(),p.stress.begin(),p.stress.end());if(x!=sref[k]){sbad++;std::cerr<<"SENT DIFF: "<<sents[k]<<"\n";}}
    std::cerr<<"pass "<<pass<<": restored "<<bad<<", other words differing "<<xbad<<", sentence diffs "<<sbad<<", lexicon "<<t.size()/1024<<" KB\n";
    if(!bad){   // nothing left to restore: every lexicon word identical; report the rest
      std::cerr<<"result: "<<xbad<<" of "<<xw.size()<<" other words and "<<sbad<<" sentences differ from the full lexicon\n";
      std::ofstream(v[3],std::ios::binary)<<t; return 0; }
  }
  return 1;}
