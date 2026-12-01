// Icon Motions: Jelly Cube + Robots Directional Rotation, plus spring jelly and squish effects
// Original mods by lil2kki (github.com/lil2kki/Jelly-Cube and
// github.com/lil2kki/Robots-Directional-Rotation). Keep their credit/license.

#include <_main.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>

// ---------- PlayerObject hook (rotation + spring jelly + squish effects) ----------
#include <Geode/modify/PlayerObject.hpp>
class $modify(JellyRobotsPlayer, PlayerObject) {
public:
	struct Fields {
		// old-style squish (used when "Spring Physics" is off)
		std::vector<std::pair<CCNode*, CCPoint>> bases;

		bool wasOnGround = false;
		double prevVel = 0.0;

		// spring jelly
		float s = 0.f;   // squash (negative) / stretch (positive) amount, 0 = normal
		float sv = 0.f;  // how fast that amount is changing
		int mode = -2;   // -2 not set up yet, -1 no jelly in this mode, 0 cube, 1 UFO, 2 robot
		bool applied = false;
		float pendingPop = 0.f; // set by a gamemode switch, applied once the spring is set up for the new mode
		std::vector<std::pair<CCNode*, CCPoint>> springBases; // normal size of each node

		// what the player looked like last step, to notice portals and flips
		bool trigInit = false;
		bool prevUpsideDown = false;
		bool prevTeleported = false;
		float prevSpeed = 0.f;
		float prevSize = 0.f;
		std::chrono::steady_clock::time_point lastTick = std::chrono::steady_clock::now();
	};

	static constexpr int SQUASH_TAG = 7731;

	// =====================================================================
	//  OLD STYLE SQUISH (fixed animation), used when Spring Physics is off
	// =====================================================================
	void squishNodes(std::vector<CCNode*> nodes, float width, float height) {
		nodes.erase(std::remove(nodes.begin(), nodes.end(), nullptr), nodes.end());
		if (nodes.empty()) return;

		bool running = nodes[0]->getActionByTag(SQUASH_TAG) != nullptr;
		if (!running) {
			m_fields->bases.clear();
			for (auto node : nodes) {
				m_fields->bases.push_back({ node, CCPoint(node->getScaleX(), node->getScaleY()) });
			}
		}

		for (auto& [node, base] : m_fields->bases) {
			if (!node) continue;
			node->stopActionByTag(SQUASH_TAG);

			auto down = CCScaleTo::create(0.05f, base.x * width, base.y * height);
			auto up = CCEaseElasticOut::create(CCScaleTo::create(0.4f, base.x, base.y), 0.4f);
			auto seq = CCSequence::create(down, up, nullptr);
			seq->setTag(SQUASH_TAG);
			node->runAction(seq);
		}
	}

	void squishUfo() {
		float width = 1.f + (1.f - static_cast<float>(SETTING(double, "UFO Squish Height"))) * 0.8f;
		float height = static_cast<float>(SETTING(double, "UFO Squish Height"));
		squishNodes({ m_iconSprite, m_iconGlow, m_vehicleSprite, m_vehicleGlow }, width, height);
	}

	void squishRobot() {
		float height = static_cast<float>(SETTING(double, "Robot Squish Height"));
		float width = 1.f + (1.f - height) * 0.8f;
		squishNodes({ m_robotSprite }, width, height);
	}

	void squishCube() {
		float height = static_cast<float>(SETTING(double, "Cube Squish Height"));
		float width = 1.f + (1.f - height) * 0.8f;
		squishNodes({ m_iconSprite, m_iconGlow }, width, height);
	}

	bool isPlainCube() {
		return !(m_isShip or m_isBall or m_isBird or m_isDart or m_isRobot or m_isSpider or m_isSwing);
	}

	// =====================================================================
	//  SPRING JELLY
	//  One spring value "s" per player: negative = squashed flat, positive = stretched tall.
	//  Events kick the spring, the spring overshoots and settles by itself.
	// =====================================================================

	// which look this gamemode gets: 0 cube, 1 UFO, 2 robot, -1 none
	int jellyMode() {
		if (m_isBird) return 1;
		if (m_isRobot) return 2;
		if (isPlainCube()) return 0;
		return -1;
	}

	std::vector<CCNode*> jellyNodes(int mode) {
		if (mode == 1) return { m_iconSprite, m_iconGlow, m_vehicleSprite, m_vehicleGlow };
		if (mode == 2) return { m_robotSprite };
		if (mode == 0) return { m_iconSprite, m_iconGlow };
		return {};
	}

	// mini icons get a bit less, big icons a bit more
	float sizeFactor() {
		return 0.5f + 0.5f * std::clamp(this->getScale(), 0.4f, 1.4f);
	}

	float strength() {
		return static_cast<float>(SETTING(double, "Jelly Strength")) * sizeFactor();
	}

	// put the nodes back to their normal size and forget the spring
	void restoreSpring() {
		if (m_fields->applied) {
			for (auto& [node, base] : m_fields->springBases) {
				if (!node) continue;
				node->setScaleX(base.x);
				node->setScaleY(base.y);
			}
		}
		m_fields->springBases.clear();
		m_fields->applied = false;
	}

	void resetSpring() {
		restoreSpring();
		m_fields->s = 0.f;
		m_fields->sv = 0.f;
		m_fields->mode = -2; // set up again on the next step
	}

	// jump, orb, pad: stretch tall
	void kickStretch(float amount) {
		m_fields->s = amount * strength();
		m_fields->sv = 0.f;
	}

	// hit something: squash flat. height is how flat (1 = normal, 0.5 = half height)
	void kickSquash(float height) {
		m_fields->s = -(1.f - height) * strength();
		m_fields->sv = 0.f;
	}

	// landing: the faster you fell, the flatter
	void landKick(double fall) {
		if (fall < 2.0) return; // tiny hop, no squash
		float norm = std::clamp(static_cast<float>(fall) / 12.f, 0.f, 1.5f);
		float amount = std::clamp(norm * 0.3f * static_cast<float>(SETTING(double, "Landing Squash Strength")), 0.06f, 0.5f);
		m_fields->s = -amount * sizeFactor();
		m_fields->sv = 0.f;
	}

	bool springOn() {
		return SETTING(bool, "Spring Physics") and jellyMode() >= 0;
	}

	// hit helpers that pick spring or old style
	void ufoHit() {
		if (SETTING(bool, "Spring Physics")) kickSquash(static_cast<float>(SETTING(double, "UFO Squish Height")));
		else squishUfo();
	}
	void robotHit() {
		if (SETTING(bool, "Spring Physics")) kickSquash(static_cast<float>(SETTING(double, "Robot Squish Height")));
		else squishRobot();
	}
	void cubeHit() {
		if (SETTING(bool, "Spring Physics")) kickSquash(static_cast<float>(SETTING(double, "Cube Squish Height")));
		else squishCube();
	}
	void robotLand(double fall) {
		if (SETTING(bool, "Spring Physics")) landKick(fall);
		else squishRobot();
	}
	void ufoLand(double fall) {
		if (SETTING(bool, "Spring Physics")) landKick(fall);
		else squishUfo();
	}

	// run the spring one step and apply the result to the icon
	void stepSpring(bool grounded, double vel) {
		int mode = jellyMode();

		// gamemode changed: put the old nodes back and remember the new ones' normal size
		if (mode != m_fields->mode) {
			restoreSpring();
			m_fields->mode = mode;
			m_fields->s = 0.f;
			m_fields->sv = 0.f;
			if (mode >= 0) {
				for (auto node : jellyNodes(mode)) {
					if (node) m_fields->springBases.push_back({ node, CCPoint(node->getScaleX(), node->getScaleY()) });
				}
				// gamemode pop: start squashed, the spring overshoots into a little pop
				if (m_fields->pendingPop != 0.f) {
					m_fields->s = m_fields->pendingPop * strength();
					m_fields->sv = 0.f;
				}
			}
			m_fields->pendingPop = 0.f;
		}

		// real time since the last step, so the spring does not depend on game speed
		auto now = std::chrono::steady_clock::now();
		float dt = std::chrono::duration<float>(now - m_fields->lastTick).count();
		m_fields->lastTick = now;
		if (mode < 0 or dt <= 0.f) return;
		dt = std::min(dt, 1.f / 30.f);

		// velocity stretch: while in the air the icon leans toward a stretch based on speed
		float target = 0.f;
		if (!grounded) {
			float vs = static_cast<float>(SETTING(double, "Velocity Stretch Strength"));
			target = std::clamp(static_cast<float>(std::abs(vel)) / 12.f * 0.3f * vs, 0.f, 0.35f) * sizeFactor();
		}

		// dash orb: while dashing, stay stretched along the dash (the icon turns to face the dash)
		if (m_isDashing and SETTING(bool, "Enable Dash Stretch")) {
			target = -0.35f * sizeFactor();
		}

		// spring: pulled toward the target, slowed by damping
		float k = static_cast<float>(SETTING(double, "Spring Stiffness"));
		float c = static_cast<float>(SETTING(double, "Spring Damping"));
		int steps = dt > 1.f / 90.f ? 2 : 1;
		float h = dt / static_cast<float>(steps);
		for (int i = 0; i < steps; i++) {
			float accel = -k * (m_fields->s - target) - c * m_fields->sv;
			m_fields->sv += accel * h;
			m_fields->s += m_fields->sv * h;
		}
		m_fields->s = std::clamp(m_fields->s, -0.75f, 1.0f);

		// settled: stop touching the sprites so nothing else gets fought with
		if (std::abs(m_fields->s) < 0.002f and std::abs(m_fields->sv) < 0.02f and target == 0.f) {
			m_fields->s = 0.f;
			m_fields->sv = 0.f;
			restoreSpring();
			// restoreSpring forgot the nodes, remember them again for the next kick
			for (auto node : jellyNodes(mode)) {
				if (node) m_fields->springBases.push_back({ node, CCPoint(node->getScaleX(), node->getScaleY()) });
			}
			return;
		}

		// tall = thin, flat = wide
		float sy = 1.f + m_fields->s;
		float sx = m_fields->s < 0.f ? 1.f - m_fields->s * 0.8f : 1.f / sy;
		for (auto& [node, base] : m_fields->springBases) {
			if (!node) continue;
			node->setScaleX(base.x * sx);
			node->setScaleY(base.y * sy);
		}
		m_fields->applied = true;
	}

	// =====================================================================
	//  HOOKS
	// =====================================================================

	$override void updateRotation(float p0) {
		// per-step: landings, UFO floor/ceiling hits, spring
		{
			bool grounded = m_isOnGround;
			double vel = m_yVelocity;
			double fall = std::abs(m_fields->prevVel); // speed just before this step
			bool landedNow = grounded and !m_fields->wasOnGround;

			// robot landing squish
			if (m_isRobot and landedNow and SETTING(bool, "Enable Robot Landing Squish")) {
				robotLand(fall);
			}

			// cube landing squash (spring physics only)
			if (isPlainCube() and landedNow and SETTING(bool, "Enable Cube Landing Squash") and springOn()) {
				landKick(fall);
			}

			// UFO squish on the level floor and ceiling (the head-hit event only covers blocks):
			//  1. it just touched the ground
			//  2. it was moving fast and suddenly stopped (hit something above or below)
			if (m_isBird and SETTING(bool, "Enable UFO Squish") and SETTING(bool, "UFO Squish On Ground And Ceiling")) {
				bool stopped = fall > 3.0 and std::abs(vel) < fall * 0.25;
				if (landedNow) ufoLand(fall);
				else if (stopped) ufoHit();
			}

			// more triggers (spring physics only): gravity flip, teleport, speed and size portals
			if (springOn()) {
				bool up = m_isUpsideDown;
				bool tele = m_wasTeleported;
				float spd = m_playerSpeed;
				float size = m_vehicleSize;

				if (m_fields->trigInit) { // skip the very first step, there is nothing to compare with yet
					if (up != m_fields->prevUpsideDown and SETTING(bool, "Enable Gravity Flip Stretch")) {
						kickStretch(0.4f);
					}
					if (tele and !m_fields->prevTeleported and SETTING(bool, "Enable Teleport Squeeze")) {
						kickStretch(0.45f);
					}
					bool speedChanged = std::abs(spd - m_fields->prevSpeed) > 0.01f;
					bool sizeChanged = std::abs(size - m_fields->prevSize) > 0.01f;
					if ((speedChanged or sizeChanged) and SETTING(bool, "Enable Portal Stretch")) {
						kickStretch(0.35f);
					}
				}

				m_fields->prevUpsideDown = up;
				m_fields->prevTeleported = tele;
				m_fields->prevSpeed = spd;
				m_fields->prevSize = size;
				m_fields->trigInit = true;
			}

			m_fields->wasOnGround = grounded;
			m_fields->prevVel = vel;

			if (SETTING(bool, "Spring Physics")) stepSpring(grounded, vel);
			else if (m_fields->mode != -2) resetSpring(); // spring turned off: clean up
		}

		// master switch: off = completely vanilla rotation
		if (!SETTING(bool, "Enable Robot Rotation")) {
			PlayerObject::updateRotation(p0);
			return;
		}

		// only robot and spider get the directional rotation
		if ((m_isRobot or m_isSpider) and !(m_isOnGround and !SETTING(bool, "Don't care if is On Ground"))) {

			auto wasSwing = m_isSwing;
			auto wasBird = m_isBird;

			if (SETTING(bool, "Use bird rotation")) m_isBird = true;
			else m_isSwing = true;

			PlayerObject::updateRotation(p0 * SETTING(double, "Delta Multiplier"));

			m_isSwing = wasSwing;
			m_isBird = wasBird;

			return;
		};
		PlayerObject::updateRotation(p0 * SETTING(double, "Global Delta Multiplier"));
	}

	// gamemode change: reset everything that was animating
	$override void switchedToMode(GameObjectType p0) {
		// old-style squish half done: put the scale back
		for (auto& [node, base] : m_fields->bases) {
			if (node and node->getActionByTag(SQUASH_TAG)) {
				node->stopActionByTag(SQUASH_TAG);
				node->setScaleX(base.x);
				node->setScaleY(base.y);
			}
		}
		m_fields->bases.clear();

		// spring: back to normal, set up again for the new mode (with a little pop)
		resetSpring();
		if (SETTING(bool, "Enable Mode Switch Pop")) m_fields->pendingPop = -0.4f;

		if (p0 == GameObjectType::ShipPortal or p0 == GameObjectType::UfoPortal) {
			// 13 and 14 are the action tags used by animatePlatformerJump
			this->m_iconSprite->stopActionByTag(13);
			this->m_iconSprite->stopActionByTag(14);
			this->m_iconGlow->stopActionByTag(13);
			this->m_iconGlow->stopActionByTag(14);
		}
		return PlayerObject::switchedToMode(p0);
	}

	// pads: stretch
	$override void bumpPlayer(float p0, int p1, bool p2, GameObject* p3) {
		if (SETTING(bool, "Enable Jelly Cube")) {
			if (springOn()) kickStretch(0.28f * p0);
			else this->animatePlatformerJump(p0);
		}
		PlayerObject::bumpPlayer(p0, p1, p2, p3);
	}
};

// ---------- jump, orb and head-hit events ----------
#include <Geode/modify/GJBaseGameLayer.hpp>
class $modify(JellyGameLayer, GJBaseGameLayer) {
	$override void gameEventTriggered(GJGameEvent p0, int p1, int p2) {
		GJBaseGameLayer::gameEventTriggered(p0, p1, p2);

		PlayerObject* player = nullptr;
		if (p2 == 1) player = m_player1;
		if (p2 == 2) player = m_player2;
		if (!player) return; // also covers p2 == 0

		auto me = static_cast<JellyRobotsPlayer*>(player);
		bool jelly = SETTING(bool, "Enable Jelly Cube");

		// stretch with the spring when this gamemode has it, otherwise the old animation
		auto jump = [&](float amount) {
			if (me->springOn()) me->kickStretch(0.28f * amount);
			else player->animatePlatformerJump(amount);
		};

		if (jelly) {
			if (p0 == GJGameEvent::NormalJump) jump(1.0f);

			if (p0 == GJGameEvent::PinkOrb) jump(0.950f);
			if (p0 == GJGameEvent::YellowOrb) jump(1.0f);
			if (p0 == GJGameEvent::RedOrb) jump(1.1f);
			if (p0 == GJGameEvent::DropOrb) jump(1.25f);
		}

		if (p0 == GJGameEvent::HitHead) {
			// m_isBird is GD's internal name for the UFO
			if (player->m_isBird and SETTING(bool, "Enable UFO Squish")) {
				me->ufoHit();
			}
			// robot and cube head-hit squish: never in platformer mode
			else if (player->m_isRobot and !player->m_isPlatformer and SETTING(bool, "Enable Robot Head-Hit Squish")) {
				me->robotHit();
			}
			else if (me->isPlainCube() and !player->m_isPlatformer and SETTING(bool, "Enable Cube Head-Hit Squish")) {
				me->cubeHit();
			}
			else if (jelly) {
				player->animatePlatformerJump(0.7f);
			}
		}
	}
};
