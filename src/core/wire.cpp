#include "core/wire.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <cmath>
#include <utility>
#include <vector>

namespace Hack
{
	namespace
	{
	struct V3
		{
			float x, y, z;
		};
		struct Model
		{
			std::vector<V3>                  v;
			std::vector<std::pair<int, int>> e;
			int Add(V3 p)
			{
				v.push_back(p);
				return int(v.size()) - 1;
			}
			void Line(V3 a, V3 b) { e.push_back({ Add(a), Add(b) }); }
			// a box from min to max: 12 edges
			void Box(V3 a, V3 b)
			{
				const V3 p[8] = { { a.x, a.y, a.z }, { b.x, a.y, a.z }, { b.x, b.y, a.z }, { a.x, b.y, a.z }, { a.x, a.y, b.z }, { b.x, a.y, b.z }, { b.x, b.y, b.z },
					{ a.x, b.y, b.z } };
				const int k[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
				for (auto& q : k) Line(p[q[0]], p[q[1]]);
			}
			// a box with bevelled edges (as many crates and terminals in the game): c = the bevel
			void ChamferBox(V3 a, V3 b, float c)
			{
				const V3  m{ (a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2 }, h{ (b.x - a.x) / 2, (b.y - a.y) / 2, (b.z - a.z) / 2 };
				c = std::min({ c, h.x * 0.45f, h.y * 0.45f, h.z * 0.45f });
				// per corner three points, one on each face that meets there: 0 on the x face, 1 on the y face, 2 on the z face
				auto pt = [&](int sx, int sy, int sz, int f) {
					const float X = f == 0 ? h.x : h.x - c, Y = f == 1 ? h.y : h.y - c, Z = f == 2 ? h.z : h.z - c;
					return V3{ m.x + float(sx) * X, m.y + float(sy) * Y, m.z + float(sz) * Z };
				};
				for (int sx : { -1, 1 })
					for (int sy : { -1, 1 })
						for (int sz : { -1, 1 }) {
							// the small corner triangle
							Line(pt(sx, sy, sz, 0), pt(sx, sy, sz, 1));
							Line(pt(sx, sy, sz, 1), pt(sx, sy, sz, 2));
							Line(pt(sx, sy, sz, 2), pt(sx, sy, sz, 0));
							// the two long lines of each bevel, to the next corner (counted once)
							if (sx < 0) Line(pt(sx, sy, sz, 1), pt(1, sy, sz, 1)), Line(pt(sx, sy, sz, 2), pt(1, sy, sz, 2));
							if (sy < 0) Line(pt(sx, sy, sz, 0), pt(sx, 1, sz, 0)), Line(pt(sx, sy, sz, 2), pt(sx, 1, sz, 2));
							if (sz < 0) Line(pt(sx, sy, sz, 0), pt(sx, sy, 1, 0)), Line(pt(sx, sy, sz, 1), pt(sx, sy, 1, 1));
						}
			}
			// a ring around a horizontal line on a chamfered box at height y (8 points)
			void Belt(float hx, float hz, float y, float c)
			{
				const V3 p[8] = { { hx - c, y, hz }, { hx, y, hz - c }, { hx, y, -hz + c }, { hx - c, y, -hz }, { -hx + c, y, -hz }, { -hx, y, -hz + c }, { -hx, y, hz - c },
					{ -hx + c, y, hz } };
				for (int i = 0; i < 8; ++i) Line(p[i], p[(i + 1) % 8]);
			}
			// a circle in the plane z = const
			void Ring(float cx, float cy, float r, float z, int n)
			{
				for (int i = 0; i < n; ++i) {
					const float a0 = float(i) / float(n) * 6.2832f, a1 = float(i + 1) / float(n) * 6.2832f;
					Line({ cx + r * std::cos(a0), cy + r * std::sin(a0), z }, { cx + r * std::cos(a1), cy + r * std::sin(a1), z });
				}
			}
			// a rectangle in the plane z = const
			void RectZ(float x0, float y0, float x1, float y1, float z)
			{
				Line({ x0, y0, z }, { x1, y0, z });
				Line({ x1, y0, z }, { x1, y1, z });
				Line({ x1, y1, z }, { x0, y1, z });
				Line({ x0, y1, z }, { x0, y0, z });
			}
		};

		// models in metres, centred on x and z, standing on y = 0
		Model Door(float W, float H, float D)
		{
			Model m;
			const float x = W / 2, z = D / 2;
			m.Box({ -x, 0, -z }, { x, H, z });  // the frame
			for (float s : { -1.0f, 1.0f }) {
				const float zz = z * s;
				m.RectZ(-x + 0.12f, 0.06f, x - 0.12f, H - 0.14f, zz);  // the opening
				m.Line({ 0, 0.06f, zz }, { 0, H - 0.14f, zz });          // two leaves
				for (float h : { 0.45f, 0.75f }) m.Line({ -x + 0.12f, H * h, zz }, { x - 0.12f, H * h, zz });
			}
			m.RectZ(0.06f, H * 0.5f, 0.2f, H * 0.58f, z + 0.02f);  // the lock panel
			return m;
		}
		// a round hatch, as airlocks on ships: a heavy frame, the round door with a hub and bolts
		Model Hatch(float W, float H, float D)
		{
			Model       m;
			const float x = W / 2, z = D / 2, cy = H / 2, r = std::min(W, H) * 0.42f;
			m.ChamferBox({ -x, 0, -z }, { x, H, z }, std::min(W, H) * 0.16f);  // the frame, strongly bevelled
			for (float s : { -1.0f, 1.0f }) m.Ring(0, cy, r, z * s, 28);       // the opening, front and back
			for (int i = 0; i < 8; ++i) {                                       // the opening's depth
				const float a = float(i) / 8 * 6.2832f;
				m.Line({ r * std::cos(a), cy + r * std::sin(a), -z }, { r * std::cos(a), cy + r * std::sin(a), z });
			}
			const float zd = z * 0.4f;
			m.Ring(0, cy, r * 0.86f, zd, 28);  // the door
			m.Ring(0, cy, r * 0.22f, zd + 0.02f, 16);  // the hub
			for (int i = 0; i < 4; ++i) {      // spokes from the hub
				const float a = float(i) / 4 * 6.2832f + 0.785f;
				m.Line({ r * 0.22f * std::cos(a), cy + r * 0.22f * std::sin(a), zd + 0.02f }, { r * 0.8f * std::cos(a), cy + r * 0.8f * std::sin(a), zd });
			}
			for (int i = 0; i < 12; ++i) {     // bolts round the frame
				const float a = float(i) / 12 * 6.2832f, rr = r * 1.1f;
				m.RectZ(rr * std::cos(a) - 0.02f, cy + rr * std::sin(a) - 0.02f, rr * std::cos(a) + 0.02f, cy + rr * std::sin(a) + 0.02f, z + 0.01f);
			}
			return m;
		}

		Model Crate(float W, float H, float D)
		{
			Model m;
			const float x = W / 2, z = D / 2;
			const float bev = std::min({ W, H, D }) * 0.12f;
			m.ChamferBox({ -x, 0, -z }, { x, H, z }, bev);
			// the lid
			const float l = H * 0.78f;
			m.Belt(x, z, l, std::min({ bev, x * 0.45f, z * 0.45f }));
			// ribs on the long sides
			for (float f : { -0.33f, 0.33f })
				for (float s : { -1.0f, 1.0f }) m.Line({ x * f, bev, z * s }, { x * f, l, z * s });
			// the lock and the handles
			m.RectZ(-0.08f, l - 0.16f, 0.08f, l - 0.04f, z + 0.02f);
			for (float s : { -1.0f, 1.0f }) {
				m.Line({ x * s, H * 0.45f, -z * 0.4f }, { (x + 0.05f) * s, H * 0.45f, -z * 0.4f });
				m.Line({ (x + 0.05f) * s, H * 0.45f, -z * 0.4f }, { (x + 0.05f) * s, H * 0.45f, z * 0.4f });
				m.Line({ (x + 0.05f) * s, H * 0.45f, z * 0.4f }, { x * s, H * 0.45f, z * 0.4f });
			}
			return m;
		}
		Model Terminal(float W, float H, float D)
		{
			Model m;
			const float x = W / 2, z = D / 2;
			m.ChamferBox({ -x * 0.55f, 0, -z }, { x * 0.55f, H * 0.08f, z }, H * 0.03f);                      // foot
			m.ChamferBox({ -x * 0.15f, H * 0.08f, -z * 0.3f }, { x * 0.15f, H * 0.55f, z * 0.3f }, x * 0.04f);  // stand
			// the screen, leaning back
			const float y0 = H * 0.52f, y1 = H, lean = D * 0.35f, t = D * 0.18f;
			const V3    p[8] = { { -x, y0, z * 0.2f }, { x, y0, z * 0.2f }, { x, y1, z * 0.2f - lean }, { -x, y1, z * 0.2f - lean }, { -x, y0, z * 0.2f - t },
            { x, y0, z * 0.2f - t }, { x, y1, z * 0.2f - lean - t }, { -x, y1, z * 0.2f - lean - t } };
			const int   k[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
			for (auto& q : k) m.Line(p[q[0]], p[q[1]]);
			// the display inside the front
			auto mix = [&](float u, float v) {
				return V3{ -x + 2 * x * u, y0 + (y1 - y0) * v, z * 0.2f - lean * v + 0.01f };
			};
			const float a = 0.08f, b = 0.92f;
			m.Line(mix(a, a), mix(b, a));
			m.Line(mix(b, a), mix(b, b));
			m.Line(mix(b, b), mix(a, b));
			m.Line(mix(a, b), mix(a, a));
			for (float v : { 0.35f, 0.55f, 0.75f }) m.Line(mix(0.16f, v), mix(0.6f + v * 0.3f, v));
			// a keyboard in front of the foot
			m.ChamferBox({ -x * 0.5f, H * 0.08f, z * 0.45f }, { x * 0.5f, H * 0.11f, z }, H * 0.012f);
			return m;
		}

		// a smooth line: every pixel near it gets the part of it the line covers (no stair steps)
		void Seg(Canvas& c, const Layout& L, float x0, float y0, float x1, float y1, float th, Rgb col, float alpha)
		{
			const float X0 = float(L.ox) + x0 * L.s, Y0 = y0 * L.s, X1 = float(L.ox) + x1 * L.s, Y1 = y1 * L.s;
			const float r = std::max(0.5f, th * L.s / 2);
			const float dx = X1 - X0, dy = Y1 - Y0, len = std::hypot(dx, dy);
			if (len < 0.01f) return;
			const bool  steep = std::abs(dy) > std::abs(dx);
			// along the major axis, a short run of pixels across
			const float a0 = steep ? std::min(Y0, Y1) : std::min(X0, X1), a1 = steep ? std::max(Y0, Y1) : std::max(X0, X1);
			const float slope = steep ? dx / dy : dy / dx;
			const float across = len / (steep ? std::abs(dy) : std::abs(dx));  // 1 / cos
			const float sa = steep ? Y0 : X0, sb = steep ? X0 : Y0;
			for (int a = int(std::floor(a0 - r)); a <= int(std::ceil(a1 + r)); ++a) {
				const float ac = std::clamp(float(a) + 0.5f, a0, a1);
				const float bc = sb + (ac - sa) * slope;
				const float endFade = std::clamp(1.0f - (std::abs(float(a) + 0.5f - ac)) / std::max(0.5f, r), 0.0f, 1.0f);
				for (int b = int(std::floor(bc - r * across - 1)); b <= int(std::ceil(bc + r * across + 1)); ++b) {
					const float d = std::abs(float(b) + 0.5f - bc) / across;  // distance to the line
					const float cov = std::clamp(r + 0.5f - d, 0.0f, 1.0f) * endFade;
					if (cov <= 0.01f) continue;
					if (steep) c.Dot(b, a, col, alpha * cov);
					else c.Dot(a, b, col, alpha * cov);
				}
			}
		}

		// the wireframe in a box: turning, tilted, in perspective; a_build 0..1 draws the edges one after the other
		void WireOf(Canvas& c, const Layout& L, const Model& m, float W, float H, float D, float bx, float by, float bw, float bh, float angleDeg, float a_build,
			float a_sweep)
		{
			const float a = angleDeg * 0.0174533f, tilt = 0.32f;  // seen from slightly above: the near side lower, the top closer
			const float size = std::max({ W, H, D * 0.8f });
			const float scale = std::min(bw, bh) * 0.62f / size;
			const float cx = bx + bw / 2, cy = by + bh * 0.53f;
			struct P
			{
				float x, y, z;
			};
			auto proj = [&](V3 p) {
				const float px = p.x, py = p.y - H / 2, pz = p.z;
				const float rx = px * std::cos(a) + pz * std::sin(a), rz = -px * std::sin(a) + pz * std::cos(a);
				const float ry = py * std::cos(tilt) - rz * std::sin(tilt), rz2 = py * std::sin(tilt) + rz * std::cos(tilt);
				const float k = 9.0f / (9.0f - rz2 / size);  // a long lens: little perspective, edges stay straight
				return P{ cx + rx * scale * k, cy - ry * scale * k, rz2 };
			};
			// the floor: a ring of dots and a turning mark
			for (int i = 0; i < 64; ++i) {
				const float t = float(i) / 64 * 6.2832f, r = size * 0.62f;
				const P     p = proj({ r * std::cos(t), 0, r * std::sin(t) });
				const bool  mark = std::fmod(t - a * 2 + 62.832f, 6.2832f) < 0.6f;
				c.Fill(L.X(p.x) - 1, L.Y(p.y) - 1, L.S(mark ? 2.4f : 1.4f), L.S(mark ? 2.4f : 1.4f), mark ? kMainLight : kEdgeDim, mark ? 1.0f : 0.8f);
			}
			const int shown = int(float(m.e.size()) * a_build + 0.999f);
			for (int i = 0; i < shown && i < int(m.e.size()); ++i) {
				const P   p0 = proj(m.v[std::size_t(m.e[std::size_t(i)].first)]), p1 = proj(m.v[std::size_t(m.e[std::size_t(i)].second)]);
				const float depth = std::clamp(0.5f + (p0.z + p1.z) / 2 / size, 0.0f, 1.0f);  // 1 near
				const bool fresh = float(i) > float(m.e.size()) * a_build - 3;
				Seg(c, L, p0.x, p0.y, p1.x, p1.y, 3.2f, kMain, 0.22f + 0.2f * depth);
				Seg(c, L, p0.x, p0.y, p1.x, p1.y, 1.1f, fresh && a_build < 1 ? kWhite : kMainLight, 0.35f + 0.65f * depth);
			}
			// the scan plane running up the object
			if (a_sweep >= 0 && a_sweep <= 1) {
				const float y = cy + bh * 0.33f - a_sweep * bh * 0.66f;
				c.Fill(L.X(bx + 8), L.Y(y), L.S(bw - 16), L.S(1.5f), kWhite, 0.55f);
				c.Fill(L.X(bx + 8), L.Y(y), L.S(bw - 16), L.S(10), kMain, 0.12f);
			}
		}


		Model Other(float W, float H, float D)
		{
			Model       m;
			const float x = W / 2, z = D / 2;
			m.Box({ -x, 0, -z }, { x, H, z });
			m.RectZ(-x * 0.8f, H * 0.1f, x * 0.8f, H * 0.9f, z + 0.01f);  // a front panel
			m.RectZ(-0.06f, H * 0.5f, 0.06f, H * 0.6f, z + 0.02f);
			return m;
		}
	}

	void DefaultSize(Kind a_kind, float a_size[3])
	{
		switch (a_kind) {
		case Kind::kDoor: a_size[0] = 2.0f, a_size[1] = 2.6f, a_size[2] = 0.3f; break;
		case Kind::kContainer: a_size[0] = 1.2f, a_size[1] = 0.8f, a_size[2] = 0.7f; break;
		case Kind::kTerminal: a_size[0] = 0.9f, a_size[1] = 1.4f, a_size[2] = 0.6f; break;
		default: a_size[0] = 1.0f, a_size[1] = 1.0f, a_size[2] = 1.0f; break;
		}
	}

	void DrawWire(Canvas& c, const Layout& L, Kind a_kind, const float a_size[3], bool a_round, float bx, float by, float bw, float bh, float a_angle,
		float a_build, float a_sweep)
	{
		const float W = std::max(0.1f, a_size[0]), H = std::max(0.1f, a_size[1]), D = std::max(0.05f, a_size[2]);
		Model       m;
		switch (a_kind) {
		case Kind::kDoor: m = a_round ? Hatch(W, H, D) : Door(W, H, D); break;
		case Kind::kContainer: m = Crate(W, H, D); break;
		case Kind::kTerminal: m = Terminal(W, H, D); break;
		default: m = Other(W, H, D); break;
		}
		WireOf(c, L, m, W, H, D, bx, by, bw, bh, a_angle, std::clamp(a_build, 0.0f, 1.0f), a_sweep);
	}

	bool RoundDoor(const std::string& a_model, const float a_size[3])
	{
		std::string m = a_model;
		for (auto& ch : m) ch = char(std::tolower(static_cast<unsigned char>(ch)));
		for (const char* k : { "hatch", "airlock", "round", "circ", "porthole", "iris" })
			if (m.find(k) != std::string::npos) return true;
		return a_size[0] > 0 && a_size[1] > 0 && a_size[0] / a_size[1] > 0.8f && a_size[0] / a_size[1] < 1.25f;
	}
}
