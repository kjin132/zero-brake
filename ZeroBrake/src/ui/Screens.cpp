// 1280x720 논리 좌표로 UI를 그려 창 크기 변경에도 메뉴가 잘리지 않게 한다.
#include "ui/Screens.h"
#include "ui/Hud.h"
#include "ui/SevenSeg.h"
#include "ui/BitmapText.h"
#include "core/Input.h"
#include "core/Mesh.h"
#include "core/Shader.h"
#include "vehicle/CarSpecs.h"
#include "vehicle/CarModel.h"
#include "render/Lighting.h"
#include "race/Ghost.h"

static const glm::vec4 WHITE(1), CYAN(0.2f, 0.85f, 1, 1), GOLD(1, 0.8f, 0.25f, 1), MUTED(0.6f, 0.69f, 0.78f, 1);
static const char* MAPS[] = { "고속 서킷", "테크니컬 서킷" };
static void Title(const std::string& s) { glfwSetWindowTitle(gWindow, ("ZERO BRAKE | " + s).c_str()); }
static void Center(const std::string& text, float y, float size, glm::vec4 c)
{ Text_Draw((1280 - Text_Width(text, size)) * 0.5f, y, text, size, c); }
static void Background()
{
	glClearColor(0.025f, 0.04f, 0.065f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
static void Preview(const Game& g, CarType type, float x, float y, float size, float yaw)
{
	glViewport((int)((x - size / 2) * gWidth / 1280), (int)((720 - y - size / 2) * gHeight / 720),
		std::max(1, (int)(size * gWidth / 1280)), std::max(1, (int)(size * gHeight / 720)));
	glm::vec3 eye(6, 3.5f, 7);
	Shader_SetMat4("view", glm::lookAt(eye, glm::vec3(0, 0.8f, 0), glm::vec3(0, 1, 0)));
	Shader_SetMat4("projection", glm::perspective(glm::radians(40.0f), (float)gWidth / gHeight * 720 / 1280, 0.1f, 100.0f));
	Lighting_Apply(g, eye);
	CarModel_DrawAt(type, glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0)), 0, 0, 1);
	glViewport(0, 0, gWidth, gHeight);
}
namespace
{
struct TitleRect
{
	float x, y, w, h;

	bool Contains(glm::vec2 p) const
	{
		return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h;
	}

	void Draw(glm::vec4 color) const { Hud_Rect(x, y, w, h, color); }
};

constexpr TitleRect HERO{56, 52, 1168, 364};
constexpr TitleRect START_BUTTON{92, 304, 254, 60};
constexpr TitleRect COURSE_CARDS[] = {{56, 474, 572, 137}, {652, 474, 572, 137}};

glm::vec2 TitleCursor()
{
	double x, y;
	int w, h;
	glfwGetCursorPos(gWindow, &x, &y);
	glfwGetWindowSize(gWindow, &w, &h);
	return {float(x * 1280 / std::max(w, 1)), float(y * 720 / std::max(h, 1))};
}

Vertex UiVertex(glm::vec2 point)
{
	return {{point.x, point.y, 0}, {0, 0, 1}, {0, 0}};
}

void AddTitleQuad(std::vector<Vertex>& v, glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d)
{
	v.insert(v.end(), {UiVertex(a), UiVertex(b), UiVertex(c), UiVertex(a), UiVertex(c), UiVertex(d)});
}

void DrawTitleMesh(const Mesh& mesh, glm::vec4 color, glm::mat4 model = glm::mat4(1))
{
	DrawOpt style;
	style.lit = false;
	style.color = color;
	Draw_Mesh(mesh, model, style);
}

void DrawTitleBackdrop()
{
	static const Mesh road = [] {
		std::vector<Vertex> v;
		AddTitleQuad(v, {848, 52}, {1139, 52}, {1224, 416}, {619, 416});
		return Mesh_Create(v);
	}();
	static const Mesh markings = [] {
		std::vector<Vertex> v;
		AddTitleQuad(v, {849, 52}, {852, 52}, {624, 416}, {619, 416});
		AddTitleQuad(v, {1135, 52}, {1139, 52}, {1224, 416}, {1219, 416});
		constexpr float dashes[][4] = {{992, 94, 990, 111}, {983, 144, 980, 169},
			{973, 206, 969, 239}, {960, 285, 952, 330}, {943, 379, 938, 416}};
		for (const auto& dash : dashes)
			AddTitleQuad(v, {dash[0], dash[1]}, {dash[0] + 4, dash[1]},
				{dash[2] + 5, dash[3]}, {dash[2], dash[3]});
		return Mesh_Create(v);
	}();
	HERO.Draw({0.047f, 0.075f, 0.124f, 1});
	DrawTitleMesh(road, {0.079f, 0.119f, 0.181f, 1});
	DrawTitleMesh(markings, {0.158f, 0.226f, 0.315f, 1});
	Hud_Rect(HERO.x, HERO.y, HERO.w, 1, {0.17f, 0.26f, 0.37f, 1});
	Hud_Rect(HERO.x, HERO.y, 212, 3, CYAN);
	Hud_Rect(HERO.x, HERO.y + HERO.h - 1, HERO.w, 1, {0.14f, 0.21f, 0.31f, 1});
}

void DrawCourseCard(int map, glm::vec2 cursor)
{
	const TitleRect& card = COURSE_CARDS[map];
	const bool fast = map == 0;
	const glm::vec4 accent = fast ? CYAN : GOLD;
	const bool hovered = card.Contains(cursor);
	const glm::vec3 base(0.046f, 0.071f, 0.111f);
	card.Draw(glm::vec4(glm::mix(base, glm::vec3(accent), hovered ? 0.16f : 0.075f), 1));
	Hud_Rect(card.x, card.y, 4, card.h, accent);

	const float textX = card.x + 26;
	const float detailY = card.y + 83;
	Text_Draw(textX, card.y + 28, MAPS[map], 30, WHITE);
	const std::string feature = fast ? "긴 추월 직선" : "연속 좌우 코너";
	Text_Draw(textX, detailY, feature, 19, accent);
	Text_Draw(textX + Text_Width(feature, 19) + 14, detailY,
		fast ? "·  인필드 S자와 헤어핀" : "·  도심 부스트 구간", 19, MUTED);
	Text_Draw(card.x + card.w - 54, card.y + 51, "→", 29, accent);
}
}

void Screens_UpdateTitle(Game& g)
{
	Title("Enter로 시작");
	static bool previous = false;
	const bool down = glfwGetMouseButton(gWindow, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
	const bool pressed = down && !previous;
	previous = down;
	if (pressed)
	{
		const glm::vec2 cursor = TitleCursor();
		for (int map = 0; map < 2; ++map)
		{
			if (!COURSE_CARDS[map].Contains(cursor)) continue;
			g.settings.mapId = map;
			g.state = GameState::Select;
			return;
		}
		if (START_BUTTON.Contains(cursor)) g.state = GameState::Select;
	}
	if (Input_Pressed(GLFW_KEY_ENTER) || Input_Pressed(GLFW_KEY_KP_ENTER)) g.state = GameState::Select;
}

void Screens_DrawTitle(const Game&)
{
	Background();
	Hud_Begin();
	DrawTitleBackdrop();
	Hud_End();

	static const Game showroom;
	const float yaw = -0.08f + 0.21f * std::sin((float)glfwGetTime() * 0.65f);
	Preview(showroom, CarType::Speed, 944, 229, 406, yaw);

	Hud_Begin();
	Text_Draw(92, 96, "ZERO BRAKE", 83, WHITE);
	Hud_Rect(94, 210, 3, 34, CYAN);
	Text_Draw(111, 205, "가장 먼저 결승선을 통과하세요", 31, glm::vec4(0.82f, 0.95f, 1.0f, 1));

	const glm::vec2 cursor = TitleCursor();
	START_BUTTON.Draw(START_BUTTON.Contains(cursor) ? glm::vec4(0.55f, 0.94f, 1.0f, 1) : CYAN);
	const glm::vec4 ink(0.025f, 0.063f, 0.092f, 1);
	Text_Draw(113, 318, "게임 시작", 25, ink);
	Hud_Rect(259, 318, 69, 32, glm::vec4(0.04f, 0.16f, 0.24f, 0.18f));
	Text_Draw(271, 324, "Enter", 17, ink);

	Text_Draw(56, 438, "서킷 카드를 클릭해 선택", 20, WHITE);
	DrawCourseCard(0, cursor);
	DrawCourseCard(1, cursor);
	Hud_Rect(56, 647, 1168, 1, glm::vec4(0.16f, 0.24f, 0.35f, 1));
	Center("↑ 가속   ↓ 제동·후진   ← → 조향   Space 드리프트   Shift 부스트   Q 종료", 670, 17, MUTED);
	Hud_End();
}

bool Screens_UpdateSelect(Game& g)
{
	auto& s = g.settings;
	if (Input_Pressed(GLFW_KEY_UP)) g.menuRow = (g.menuRow + 2) % 3;
	if (Input_Pressed(GLFW_KEY_DOWN)) g.menuRow = (g.menuRow + 1) % 3;
	int d = (Input_Pressed(GLFW_KEY_RIGHT) ? 1 : 0) - (Input_Pressed(GLFW_KEY_LEFT) ? 1 : 0);
	if (g.menuRow == 0) s.playerCar = (CarType)(((int)s.playerCar + d + 3) % 3);
	if (g.menuRow == 1) s.mapId = (s.mapId + d + 2) % 2;
	if (g.menuRow == 2) s.aiCount = glm::clamp(s.aiCount + d, 1, 3);
	if (Input_Pressed(GLFW_KEY_ESCAPE)) { g.state = GameState::Title; return false; }
	Title(std::string(CarSpec_Get(s.playerCar).name) + " | " + MAPS[s.mapId]);
	return Input_Pressed(GLFW_KEY_ENTER) || Input_Pressed(GLFW_KEY_KP_ENTER);
}
void Screens_DrawSelect(const Game& g)
{
	Background(); Preview(g, g.settings.playerCar, 930, 300, 450, (float)glfwGetTime() * 0.5f);
	Hud_Begin();
	Text_Draw(60, 45, "경기 설정", 40, WHITE);
	Text_Draw(60, 107, "차량과 서킷, 상대 차량 수를 선택하세요", 18, MUTED);
	const char* labels[] = { "차량", "서킷", "AI 상대 수" };
	const std::string values[] = { CarSpec_Get(g.settings.playerCar).name, MAPS[g.settings.mapId], std::to_string(g.settings.aiCount) };
	for (int i = 0; i < 3; ++i)
	{
		float y = 176.0f + i * 126;
		bool selected = i == g.menuRow;
		Hud_Rect(60, y, 560, 102, selected ? glm::vec4(0.09f, 0.23f, 0.3f, 1) : glm::vec4(0.055f, 0.09f, 0.14f, 1));
		if (selected) Hud_Rect(60, y, 4, 102, CYAN);
		Text_Draw(82, y + 16, labels[i], 17, MUTED);
		Text_Draw(82, y + 49, values[i], i == 1 ? 21.0f : 25.0f, selected ? CYAN : WHITE);
		Text_Draw(565, y + 49, "<>" , 18, MUTED);
	}
	const CarSpec& spec = CarSpec_Get(g.settings.playerCar);
	const char* stats[] = { "최고 속도", "가속력", "조향 성능" };
	float amounts[] = { spec.maxSpeed / 60, spec.accel / 20, spec.steerRate / 140 };
	for (int i = 0; i < 3; ++i)
	{
		float y = 440.0f + i * 36;
		Text_Draw(750, y, stats[i], 17, MUTED);
		Hud_Rect(930, y, 250, 17, glm::vec4(1, 1, 1, 0.1f));
		Hud_Rect(930, y, 250 * amounts[i], 17, CYAN);
	}
	float best = Ghost_BestTime(g.settings.mapId, g.settings.playerCar);
	Text_Draw(750, 565, "개인 최고 기록", 17, GOLD);
	Text_Draw(750, 593, best > 0 ? Hud_FormatTime(best) : "아직 기록이 없습니다", 22, WHITE);
	Text_Draw(60, 598, "총 3바퀴 / 제한 시간 5분", 18, GOLD);
	Text_Draw(60, 668, "↑ ↓ 항목 선택  ← → 설정 변경  Enter 경기 시작  Esc 뒤로", 18, CYAN);
	Hud_End();
}
void Screens_DrawCountdown(const Game& g)
{
	Hud_Begin();
	Hud_Rect(540, 260, 200, 210, glm::vec4(0.02f, 0.04f, 0.08f, 0.8f));
	SevenSeg_Text(600, 280, std::to_string(std::max(1, (int)std::ceil(g.countdown))), 140, GOLD);
	Center("출발 준비", 452, 18, WHITE); Hud_End();
}
void Screens_DrawPause(const Game&)
{
	Hud_Begin(); Hud_Rect(0, 0, 1280, 720, glm::vec4(0, 0, 0, 0.75f));
	Center("일시정지", 280, 58, WHITE); Center("P 계속하기   Esc 처음으로   Q 종료", 388, 18, CYAN); Hud_End();
}
bool Screens_UpdateResult(Game& g)
{
	Title(g.race.timeOver ? "시간 초과 | Enter로 다시 시작" : "경기 종료 | Enter로 다시 시작");
	return Input_Pressed(GLFW_KEY_ENTER) || Input_Pressed(GLFW_KEY_KP_ENTER);
}
void Screens_DrawResult(const Game& g)
{
	Hud_Begin(); Hud_Rect(0, 0, 1280, 720, glm::vec4(0.015f, 0.025f, 0.045f, 0.93f));
	Center(g.race.timeOver ? "시간 초과" : (g.cars[0].rank == 1 ? "우승!" : "경기 종료"), 45, 42, g.race.timeOver ? glm::vec4(1, 0.3f, 0.2f, 1) : GOLD);
	Text_Draw(150, 135, "순위", 18, MUTED); Text_Draw(260, 135, "참가자 / 차량", 18, MUTED);
	Text_Draw(690, 135, "상태", 18, MUTED); Text_Draw(970, 135, "기록", 18, MUTED);
	for (int rank = 1; rank <= g.carCount; ++rank)
		for (int i = 0; i < g.carCount; ++i)
		{
			const Car& c = g.cars[i]; if (!c.active || c.rank != rank) continue;
			float y = 175.0f + (rank - 1) * 72;
			Hud_Rect(130, y, 1020, 60, c.isPlayer ? glm::vec4(0.08f, 0.22f, 0.29f, 1) : glm::vec4(1, 1, 1, 0.04f));
			Text_Draw(152, y + 20, std::to_string(rank), 22, c.isPlayer ? CYAN : WHITE);
			Text_Draw(260, y + 20, std::string(c.isPlayer ? "플레이어 / " : "AI / ") + CarSpec_Get(c.type).name, 18, WHITE);
			std::string status = c.finished ? "완주" : "바퀴 " + std::to_string(std::min(c.lap + 1, g.settings.laps)) + "/" + std::to_string(g.settings.laps);
			if (g.race.timeOver && c.isPlayer) status = "시간 초과";
			Text_Draw(690, y + 20, status, 17, c.finished ? GOLD : MUTED);
			Text_Draw(970, y + 20, c.finished ? Hud_FormatTime(c.finishTime) : "--:--.--", 17, WHITE);
		}
	Text_Draw(150, 505, "총 시간 " + Hud_FormatTime(g.race.time), 19, WHITE);
	Text_Draw(150, 549, "이번 경기 최고 " + (g.race.bestLap > 0 ? Hud_FormatTime(g.race.bestLap) : "--:--.--"), 17, MUTED);
	float best = Ghost_BestTime(g.settings.mapId, g.settings.playerCar);
	Text_Draw(690, 549, "개인 최고 " + (best > 0 ? Hud_FormatTime(best) : "--:--.--"), 17, GOLD);
	Center("Enter 다시 시작   Q 종료", 660, 19, CYAN); Hud_End();
}
