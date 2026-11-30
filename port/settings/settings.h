#pragma once
// The game's registry settings, for the slices that start the game.

namespace PortSettings
{
// Writes the port's defaults where the game reads them; before the game starts, on the game's thread.
void SeedRegistryDefaults();
} // namespace PortSettings
