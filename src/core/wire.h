// The target as a turning wireframe: a simple model per kind of object (door, container, terminal), stretched to the
// object's real size (its bounds in the game).
#pragma once

#include "core/style.h"
#include "core/target.h"

namespace Hack
{
	// a size for the model when the game gave none (metres: width, height, depth)
	inline constexpr float kDoorDepth = 0.15f;  // metres: every door is drawn this thick
	void DefaultSize(Kind a_kind, float a_size[3]);
	// draws the model in the box: a_angle in degrees, a_build 0..1 (edges one after the other), a_sweep 0..1 a scan plane
	// running up (outside 0..1: none)
	// a_round: a door is a round hatch (airlocks)
	void DrawWire(Canvas& c, const Layout& L, Kind a_kind, const float a_size[3], bool a_round, float bx, float by, float bw, float bh, float a_angle,
		float a_build, float a_sweep);
	// a smooth line (design units), as the wireframes draw them
	void SmoothLine(Canvas& c, const Layout& L, float x0, float y0, float x1, float y1, float a_th, Rgb a_col, float a_alpha);
	// whether a door is round: its model's path names a hatch or an airlock, or it is about as wide as high
	bool RoundDoor(const std::string& a_model, const float a_size[3]);
}
