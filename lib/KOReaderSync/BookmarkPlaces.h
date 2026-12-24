#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

// The identity a bookmark has on a CrossPoint sync server, kept per book. There the id is a hash of the KOReader
// xpointer, so it is worked out once for a place (spine item, position in 1/10000 of it) and then reused: it must not
// change with the page layout, and a bookmark received from the server keeps the server's identity.
namespace bookmarkplaces {

inline constexpr int kScale = 10000;
inline constexpr int kNear = 30;  // places of one spine item closer than this are one bookmark
inline constexpr size_t kMax = 200;

struct Place {
  uint16_t spine = 0;
  uint16_t q = 0;
  std::string id;
  std::string xpath;
};

inline int find(const std::vector<Place>& places, const uint16_t spine, const uint16_t q) {
  for (size_t i = 0; i < places.size(); ++i) {
    if (places[i].spine == spine && places[i].q == q) return static_cast<int>(i);
  }
  return -1;
}

inline void put(std::vector<Place>& places, Place place) {
  const int at = find(places, place.spine, place.q);
  if (at >= 0) {
    places[static_cast<size_t>(at)] = std::move(place);
  } else if (places.size() < kMax) {
    places.push_back(std::move(place));
  }
}

inline bool isNear(const uint16_t a, const uint16_t b) {
  return std::abs(static_cast<int>(a) - static_cast<int>(b)) < kNear;
}

// Forgets the places for which `present(spine, q)` is false.
template <typename Present>
void retain(std::vector<Place>& places, Present present) {
  places.erase(std::remove_if(places.begin(), places.end(),
                              [&](const Place& p) { return !present(p.spine, p.q); }),
               places.end());
}

}  // namespace bookmarkplaces
