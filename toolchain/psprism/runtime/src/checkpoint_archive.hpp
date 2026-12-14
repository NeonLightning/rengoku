#pragma once
#include <array>
#include <atomic>
#include <cstring>
#include <deque>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace checkpoint {
// Versioned, bounded local checkpoint archive. Host pointers and locks are
// excluded by the explicit field lists in checkpoint_storage.inc.
struct Archive {
  bool reading{};
  std::vector<std::uint8_t> bytes;
  std::size_t cursor{};
  void raw(void* p, std::size_t n) {
    if (n > 128U*1024U*1024U) throw std::runtime_error("checkpoint field too large");
    if (reading) {
      if (cursor > bytes.size() || n > bytes.size()-cursor)
        throw std::runtime_error("truncated checkpoint");
      if (n) std::memcpy(p,bytes.data()+cursor,n);
      cursor += n;
    } else {
      if (bytes.size()+n > 256U*1024U*1024U) throw std::runtime_error("checkpoint too large");
      const auto* b=static_cast<const std::uint8_t*>(p);
      if (n) bytes.insert(bytes.end(),b,b+n);
    }
  }
  template<class... T> void operator()(T&... v) { (one(v),...); }
  template<class T> void one(T& v) {
    if constexpr(std::is_arithmetic_v<T> || std::is_enum_v<T>) raw(&v,sizeof(v));
    else fields(*this,v);
  }
  template<class T> void one(std::atomic<T>& v) { T copy=v.load(); one(copy); if(reading)v.store(copy); }
  template<class T,std::size_t N> void one(T (&v)[N]) { for(auto& x:v) one(x); }
  template<class T,std::size_t N> void one(std::array<T,N>& v) { for(auto& x:v) one(x); }
  std::uint64_t count(std::size_t size, std::uint64_t limit=1048576U) {
    std::uint64_t n=size; one(n);
    if(n>limit) throw std::runtime_error("checkpoint collection too large");
    return n;
  }
  void one(std::string& s) { auto n=count(s.size()); if(reading)s.resize(n); raw(s.data(),n); }
  void one(std::filesystem::path& p) { auto s=p.string();one(s);if(reading)p=s; }
  template<class T> void one(std::vector<T>& v) {
    auto n=count(v.size(),std::is_same_v<T,std::uint8_t>?128U*1024U*1024U:1048576U);
    if(reading)v.resize(n);
    if constexpr(std::is_arithmetic_v<T>)raw(v.data(),n*sizeof(T));
    else for(auto& x:v)one(x);
  }
  template<class T> void one(std::deque<T>& v) { auto n=count(v.size());if(reading)v.resize(n);for(auto& x:v)one(x); }
  template<class T> void one(std::shared_ptr<T>& v) { bool present=bool(v);one(present);if(reading)v=present?std::make_shared<T>():nullptr;if(present)one(*v); }
  template<class K,class V> void one(std::unordered_map<K,V>& m) {
    auto n=count(m.size());
    if(reading){m.clear();for(std::uint64_t i=0;i<n;++i){K k{};V v{};one(k);one(v);if(!m.emplace(std::move(k),std::move(v)).second)throw std::runtime_error("duplicate checkpoint key");}}
    else for(auto& [k,v]:m){K key=k;one(key);one(v);}
  }
  template<class T> void one(std::unordered_set<T>& s) {
    auto n=count(s.size());if(reading){s.clear();for(std::uint64_t i=0;i<n;++i){T v{};one(v);s.insert(v);}}
    else for(auto v:s)one(v);
  }
};
} // namespace checkpoint
