#pragma once

class AHUD;
class UCanvas;
class ADawnRunGameState;
class ADawnRunCharacter;

namespace DawnRunMissionMap
{
	void Draw(AHUD& HUD, UCanvas& Canvas, const ADawnRunGameState& GS, const ADawnRunCharacter& Player);
}
