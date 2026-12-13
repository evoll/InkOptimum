#pragma once

class Activity;
class GfxRenderer;
class MappedInputManager;

namespace reset_flow {
// Settings > System > Reset device. Pick a level (settings / networks and accounts / reading data / everything), confirm
// (twice for the last two), then the card is cleaned and the device restarts. Books are never touched.
void open(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput);
}  // namespace reset_flow
