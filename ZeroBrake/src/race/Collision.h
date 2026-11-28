// [담당: 진우석] 충돌 처리 (트랙 경계 벽, 차량끼리)
#pragma once
#include "core/GameTypes.h"

bool Collision_Update(Game& g);  // 이번 스텝에 플레이어가 벽, 장애물 또는 다른 차와 접촉했으면 true
