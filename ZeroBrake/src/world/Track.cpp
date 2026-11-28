// =====================================================================================
//  [담당: 유현조] 트랙 2종
//  - 조절점(kMap0/kMap1)을 Catmull-Rom 곡선으로 이어 중심선을 만들고,
//    각 점의 좌우(수직 방향)로 도로 폭/2 만큼 벌려 도로 메시를 생성
//  - 조절점 순서 = 주행 방향, [0] 근처가 출발선
//  고속/테크니컬 도로, 16개 체크포인트, 패드와 장애물을 생성한다.
// =====================================================================================
#include "world/Track.h"
#include "core/Mesh.h"
#include "render/Texture.h"

// ---- 조절점 (x, z) ----
// 맵 0: 관중석 추월 직선 → 바깥 고속 코너 → 인필드 S자 → 큰 헤어핀 → 부스트 직선
static const glm::vec2 kMap0[] = {
	{0, 0}, {0, 95}, {0, 165},
	{18, 210}, {55, 228}, {100, 222}, {136, 192}, {145, 150},
	{132, 109}, {153, 76}, {201, 70}, {259, 65},
	{296, 44}, {308, 11}, {293, -18}, {261, -33},
	{208, -33}, {149, -33}, {109, -50}, {80, -82},
	{45, -101}, {12, -82}, {0, -43}
};
// 맵 1: 도심 좌우 전환 → 시가지 부스트 직선 → 외곽 코너 → 짧은 후반 좌우 전환
static const glm::vec2 kMap1[] = {
	{0, 0}, {0, 48}, {15, 75}, {46, 78}, {67, 62}, {73, 39}, {94, 26}, {127, 28},
	{164, 30}, {201, 32}, {234, 22}, {250, -3}, {248, -30}, {229, -49},
	{198, -54}, {162, -53}, {128, -53}, {105, -71}, {100, -102},
	{75, -121}, {45, -108}, {25, -84}, {9, -62}, {1, -37}
};

static const float kRoadWidth[2] = { 16.0f, 12.0f };
static const int kCheckpointCount = 16;
static constexpr int SAMPLES_PER_SECTION = 20;
static constexpr float CURB_WIDTH = 1.2f;
static constexpr float WALL_THICKNESS = 0.4f;
static constexpr float WALL_HEIGHT = 0.76f;

// 섹션 번호와 0~1 구간 위치를 지정해 패드와 장애물의 위치를 코스마다 설계한다.
struct Placement { int section; float fraction; float lateral; };
static constexpr Placement kPads[2][2] = {
	{{0, 0.42f, 0}, {15, 0.20f, 0}},
	{{7, 0.08f, 0}, {14, 0.11f, 0}}
};
static constexpr Placement kBlocks[2][2] = {
	{{6, 0.50f, 0.36f}, {19, 0.53f, -0.36f}},
	{{2, 0.25f, 0.37f}, {17, 0.10f, -0.37f}}
};

static Mesh sRoad, sCurbL, sCurbR, sWalls, sLaneMarks;
static Mesh sPadFace, sPadRim, sPadArrows;

float Track_BarrierHalfWidth(const Track& t) { return t.roadWidth * 0.5f + CURB_WIDTH; }

static glm::vec2 CatmullRom(glm::vec2 p0, glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, float t)
{
	float t2 = t * t, t3 = t2 * t;
	return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

static glm::vec3 TangentAt(const Track& t, int i)
{
	int n = (int)t.center.size();
	glm::vec3 d = t.center[(i + 1) % n] - t.center[(i - 1 + n) % n];
	d.y = 0.0f;
	return glm::normalize(d);
}

// 중심선을 따라 띠 메시 만들기 (inner < outer, 중심에서 오른쪽으로의 거리. 왼쪽은 음수)
static Mesh BuildStrip(const Track& t, float inner, float outer, float height, float uvScaleV)
{
	std::vector<Vertex> v;
	int n = (int)t.center.size();
	float dist = 0.0f;
	for (int i = 0; i < n; i++)
	{
		int j = (i + 1) % n;
		glm::vec3 ti = TangentAt(t, i), tj = TangentAt(t, j);
		glm::vec3 li(-ti.z, 0, ti.x), lj(-tj.z, 0, tj.x);   // 진행 방향 오른쪽 (Car_Right 와 같은 공식)
		glm::vec3 up(0, 1, 0), h(0, height, 0);
		float seg = glm::length(t.center[j] - t.center[i]);
		float v0 = dist / uvScaleV, v1 = (dist + seg) / uvScaleV;
		dist += seg;

		glm::vec3 a = t.center[i] + li * inner + h, b = t.center[i] + li * outer + h;
		glm::vec3 c = t.center[j] + lj * outer + h, d = t.center[j] + lj * inner + h;
		// inner < outer 로 넘기면 위에서 볼 때 반시계(앞면)가 됨
		v.push_back({ a, up, {0, v0} }); v.push_back({ b, up, {1, v0} }); v.push_back({ c, up, {1, v1} });
		v.push_back({ a, up, {0, v0} }); v.push_back({ c, up, {1, v1} }); v.push_back({ d, up, {0, v1} });
	}
	return Mesh_Create(v);
}

struct TrackSample
{
	glm::vec3 pos;
	glm::vec3 forward;
};

// 길이가 다른 스플라인 구간에서도 주행 거리를 기준으로 일정하게 배치한다.
static TrackSample SampleAtDistance(const Track& t, const std::vector<float>& distances, float meters)
{
	const int n = (int)t.center.size();
	const auto next = std::upper_bound(distances.begin(), distances.end(), meters);
	const int i = std::min((int)(next - distances.begin()) - 1, n - 1);
	const int j = (i + 1) % n;
	const float u = (meters - distances[i]) / (distances[i + 1] - distances[i]);
	return {glm::mix(t.center[i], t.center[j], u), glm::normalize(glm::mix(TangentAt(t, i), TangentAt(t, j), u))};
}

static Mesh BuildLaneMarks(const Track& t, const std::vector<float>& distances)
{
	constexpr float spacing = 9.0f;
	const glm::vec3 up(0, 1, 0);
	const glm::vec2 uv(0.0f);
	std::vector<Vertex> vertices;
	for (float meters = spacing; meters < distances.back() - 4.0f; meters += spacing)
	{
		const TrackSample sample = SampleAtDistance(t, distances, meters);
		const glm::vec3 pos = sample.pos + glm::vec3(0, 0.042f, 0);
		const glm::vec3 along = sample.forward * 1.25f;
		const glm::vec3 side(-sample.forward.z * 0.09f, 0, sample.forward.x * 0.09f);
		const glm::vec3 a = pos - along - side, b = pos - along + side;
		const glm::vec3 c = pos + along + side, d = pos + along - side;
		vertices.insert(vertices.end(), {{a, up, uv}, {b, up, uv}, {c, up, uv},
			{a, up, uv}, {c, up, uv}, {d, up, uv}});
	}
	return Mesh_Create(vertices);
}

static glm::vec3 TrackPosition(const Track& t, const Placement& placement)
{
	int i = placement.section * SAMPLES_PER_SECTION + (int)std::round(placement.fraction * SAMPLES_PER_SECTION);
	glm::vec3 tangent = TangentAt(t, i);
	glm::vec3 right(-tangent.z, 0, tangent.x);
	return t.center[i % (int)t.center.size()] + right * (t.roadWidth * placement.lateral);
}

static Mesh BuildWalls(const Track& t)
{
	const float inner = Track_BarrierHalfWidth(t);
	const glm::vec3 top(0, WALL_HEIGHT, 0);
	std::vector<Vertex> vertices;
	vertices.reserve(t.center.size() * 36);
	auto quad = [&vertices](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 normal)
	{
		const glm::vec2 uv(0.0f);
		vertices.insert(vertices.end(), {{a, normal, uv}, {b, normal, uv}, {c, normal, uv},
			{a, normal, uv}, {c, normal, uv}, {d, normal, uv}});
	};
	const int n = (int)t.center.size();
	for (int i = 0; i < n; ++i)
	{
		int j = (i + 1) % n;
		glm::vec3 a = TangentAt(t, i), b = TangentAt(t, j);
		glm::vec3 rightA(-a.z, 0, a.x), rightB(-b.z, 0, b.x);
		for (float side : {-1.0f, 1.0f})
		{
			glm::vec3 p = t.center[i] + rightA * (side * inner), q = t.center[j] + rightB * (side * inner);
			glm::vec3 outerP = p + rightA * (side * WALL_THICKNESS), outerQ = q + rightB * (side * WALL_THICKNESS);
			glm::vec3 outward = glm::normalize(rightA + rightB) * side;
			if (side > 0)
			{
				std::swap(p, q);
				std::swap(outerP, outerQ);
			}
			quad(p, q, q + top, p + top, -outward);
			quad(outerQ, outerP, outerP + top, outerQ + top, outward);
			quad(p + top, q + top, outerQ + top, outerP + top, {0, 1, 0});
		}
	}
	return Mesh_Create(vertices);
}

static Mesh BuildPadSurface(float innerRadius, float outerRadius)
{
	constexpr int segments = 48;
	const glm::vec3 up(0, 1, 0);
	const glm::vec2 uv(0.0f);
	std::vector<Vertex> vertices;
	for (int i = 0; i < segments; ++i)
	{
		float a = 2 * PI * i / segments, b = 2 * PI * (i + 1) / segments;
		glm::vec3 dirA(std::cos(a), 0, std::sin(a)), dirB(std::cos(b), 0, std::sin(b));
		glm::vec3 innerA = dirA * innerRadius, innerB = dirB * innerRadius;
		glm::vec3 outerA = dirA * outerRadius, outerB = dirB * outerRadius;
		vertices.insert(vertices.end(), {{innerA, up, uv}, {outerB, up, uv}, {outerA, up, uv}});
		if (innerRadius > 0)
			vertices.insert(vertices.end(), {{innerA, up, uv}, {innerB, up, uv}, {outerB, up, uv}});
	}
	return Mesh_Create(vertices);
}

static Mesh BuildPadArrows()
{
	const glm::vec3 up(0, 1, 0);
	const glm::vec2 uv(0.0f);
	std::vector<Vertex> vertices;
	for (float z : {-0.64f, 0.76f})
	{
		// Two thick chevrons point along local +Z. A slight lift avoids overlap with the pad face.
		constexpr float height = 0.016f;
		glm::vec3 tip(0, height, z + 0.6f), notch(0, height, z + 0.10f);
		glm::vec3 rightFront(1.42f, height, z - 0.29f), rightBack(1.42f, height, z - 0.79f);
		glm::vec3 leftFront(-rightFront.x, height, rightFront.z), leftBack(-rightBack.x, height, rightBack.z);
		vertices.insert(vertices.end(), {
			{tip, up, uv}, {rightFront, up, uv}, {rightBack, up, uv},
			{tip, up, uv}, {rightBack, up, uv}, {notch, up, uv},
			{tip, up, uv}, {notch, up, uv}, {leftBack, up, uv},
			{tip, up, uv}, {leftBack, up, uv}, {leftFront, up, uv}
		});
	}
	return Mesh_Create(vertices);
}

void Track_Build(Track& t, int mapId)
{
	t = Track();
	t.mapId = mapId;
	t.roadWidth = kRoadWidth[mapId == 0 ? 0 : 1];

	const glm::vec2* cp = (mapId == 0) ? kMap0 : kMap1;
	int m = (mapId == 0) ? (int)(sizeof(kMap0) / sizeof(kMap0[0])) : (int)(sizeof(kMap1) / sizeof(kMap1[0]));

	// 조절점 사이를 촘촘한 점으로
	for (int i = 0; i < m; i++)
		for (int k = 0; k < SAMPLES_PER_SECTION; k++)
		{
			glm::vec2 p = CatmullRom(cp[(i - 1 + m) % m], cp[i], cp[(i + 1) % m], cp[(i + 2) % m], (float)k / SAMPLES_PER_SECTION);
			t.center.push_back(glm::vec3(p.x, 0.0f, p.y));
		}

	const int n = (int)t.center.size();
	std::vector<float> distances(n + 1, 0.0f);
	for (int i = 0; i < n; ++i)
		distances[i + 1] = distances[i] + glm::length(t.center[(i + 1) % n] - t.center[i]);
	for (int c = 0; c < kCheckpointCount; ++c)
	{
		const TrackSample gate = SampleAtDistance(t, distances, distances.back() * c / kCheckpointCount);
		t.checkpoints.push_back({gate.pos, gate.forward, Track_BarrierHalfWidth(t)});
	}
	t.startPos = t.checkpoints[0].pos;
	t.startYaw = std::atan2(t.checkpoints[0].forward.x, t.checkpoints[0].forward.z);

	const int layout = mapId == 0 ? 0 : 1;
	for (const Placement& pad : kPads[layout]) t.boostPads.push_back(TrackPosition(t, pad));
	for (const Placement& block : kBlocks[layout])
		t.obstacles.push_back({TrackPosition(t, block), {1.4f, 1.0f, 1.4f}});

	Mesh_Destroy(sRoad); Mesh_Destroy(sCurbL); Mesh_Destroy(sCurbR); Mesh_Destroy(sWalls); Mesh_Destroy(sLaneMarks);
	const float hw = t.roadWidth * 0.5f;
	const float wall = Track_BarrierHalfWidth(t);
	sRoad = BuildStrip(t, -hw, hw, 0.02f, t.roadWidth);
	sCurbL = BuildStrip(t, hw, wall, 0.04f, 2.4f);
	sCurbR = BuildStrip(t, -wall, -hw, 0.04f, 2.4f);
	sWalls = BuildWalls(t);
	sLaneMarks = BuildLaneMarks(t, distances);
	if (!sPadFace.vao)
	{
		// The outer rim uses the gameplay radius, so the visible edge marks where boost activates.
		constexpr float rimWidth = 0.38f;
		sPadFace = BuildPadSurface(0, BOOST_PAD_RADIUS - rimWidth);
		sPadRim = BuildPadSurface(BOOST_PAD_RADIUS - rimWidth, BOOST_PAD_RADIUS);
		sPadArrows = BuildPadArrows();
	}
}

void Track_Draw(const Track& t)
{
	DrawOpt road; road.texture = Texture_Get(TexId::Road);
	Draw_Mesh(sRoad, glm::mat4(1.0f), road);

	DrawOpt curb; curb.texture = Texture_Get(TexId::Curb);
	Draw_Mesh(sCurbL, glm::mat4(1.0f), curb);
	Draw_Mesh(sCurbR, glm::mat4(1.0f), curb);

	// 출발·결승선 (체커 무늬)
	if (!t.checkpoints.empty())
	{
		const Checkpoint& s = t.checkpoints[0];
		glm::mat4 m = glm::translate(glm::mat4(1.0f), s.pos + glm::vec3(0, 0.05f, 0));
		m = glm::rotate(m, std::atan2(s.forward.x, s.forward.z), glm::vec3(0, 1, 0));
		m = glm::scale(m, glm::vec3(t.roadWidth, 1.0f, 2.0f));
		DrawOpt fin; fin.texture = Texture_Get(TexId::Checker);
		Draw_Mesh(gQuad, m, fin);
	}

	DrawOpt laneMark; laneMark.color = glm::vec4(0.95f, 0.87f, 0.45f, 1);
	Draw_Mesh(sLaneMarks, glm::mat4(1), laneMark);
	// 출발선 아치
	glm::mat4 gate = glm::rotate(glm::translate(glm::mat4(1), t.startPos), t.startYaw, glm::vec3(0,1,0));
	float post = Track_BarrierHalfWidth(t) + 0.4f;
	Draw_Box(gate, {-post,3.0f,0}, {0.8f,6.0f,0.8f}, glm::vec4(0.18f,0.23f,0.3f,1));
	Draw_Box(gate, {post,3.0f,0}, {0.8f,6.0f,0.8f}, glm::vec4(0.18f,0.23f,0.3f,1));
	Draw_Box(gate, {0,6.0f,0}, {post*2+0.8f,0.9f,0.7f}, glm::vec4(0.12f,0.16f,0.22f,1));
	for (int i = -3; i <= 3; ++i)
		Draw_Box(gate, {(float)i*1.2f,6.0f,-0.38f}, {0.6f,0.55f,0.08f},
			i % 2 == 0 ? glm::vec4(1) : glm::vec4(0.1f,0.8f,1,1));

	// 어두운 바탕과 밝은 테두리/화살표를 대비시켜 낮과 밤에 모두 읽히게 한다.
	DrawOpt padFace; padFace.color = glm::vec4(0.025f, 0.16f, 0.23f, 1); padFace.emissive = 0.20f;
	DrawOpt padRim; padRim.color = glm::vec4(0.10f, 0.89f, 1.0f, 1); padRim.emissive = 0.65f;
	DrawOpt padArrows; padArrows.color = glm::vec4(0.93f, 1.0f, 1.0f, 1); padArrows.emissive = 0.75f;
	for (const glm::vec3& p : t.boostPads)
	{
		glm::vec3 tangent = TangentAt(t, Track_NearestIndex(t, p));
		float yaw = std::atan2(tangent.x, tangent.z);
		glm::mat4 model = glm::translate(glm::mat4(1), p + glm::vec3(0, 0.06f, 0));
		model = glm::rotate(model, yaw, glm::vec3(0, 1, 0));
		Draw_Mesh(sPadFace, model, padFace);
		Draw_Mesh(sPadRim, model, padRim);
		Draw_Mesh(sPadArrows, model, padArrows);
	}

	DrawOpt wall; wall.color = glm::vec4(0.78f, 0.83f, 0.88f, 1.0f);
	Draw_Mesh(sWalls, glm::mat4(1), wall);

	for (const Obstacle& o : t.obstacles)
		Draw_Box(glm::mat4(1.0f), o.pos + glm::vec3(0, o.size.y * 0.5f, 0), o.size, glm::vec4(1.0f, 0.5f, 0.1f, 1.0f));
}

int Track_NearestIndex(const Track& t, glm::vec3 p)
{
	int best = 0;
	float bestD = 1e30f;
	for (int i = 0; i < (int)t.center.size(); i++)
	{
		glm::vec3 d = t.center[i] - p;
		float dd = d.x * d.x + d.z * d.z;
		if (dd < bestD) { bestD = dd; best = i; }
	}
	return best;
}

float Track_DistanceFromCenter(const Track& t, glm::vec3 p, glm::vec3* nearest, glm::vec3* tangent)
{
	int n = (int)t.center.size();
	float bestD = 1e30f;
	glm::vec3 bestP(0.0f), bestT(0, 0, 1);
	for (int i = 0; i < n; i++)
	{
		glm::vec3 a = t.center[i], b = t.center[(i + 1) % n];
		glm::vec3 ab = b - a; ab.y = 0.0f;
		glm::vec3 ap = p - a; ap.y = 0.0f;
		float len2 = glm::dot(ab, ab);
		float k = len2 > 0.0f ? glm::clamp(glm::dot(ap, ab) / len2, 0.0f, 1.0f) : 0.0f;
		glm::vec3 q = a + ab * k;
		glm::vec3 d = p - q; d.y = 0.0f;
		float dd = glm::dot(d, d);
		if (dd < bestD) { bestD = dd; bestP = q; bestT = len2 > 0.0f ? glm::normalize(ab) : bestT; }
	}
	if (nearest) *nearest = bestP;
	if (tangent) *tangent = bestT;
	return std::sqrt(bestD);
}
