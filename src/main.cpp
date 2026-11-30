// Icon Motions: Jelly Cube + Robots Directional Rotation, plus UFO head-hit squish
// Original mods by lil2kki (github.com/lil2kki/Jelly-Cube and
// github.com/lil2kki/Robots-Directional-Rotation). Keep their credit/license.

#include <_main.hpp>

// ---------- PlayerObject hook (rotation + jelly + UFO squish) ----------
#include <Geode/modify/PlayerObject.hpp>
class $modify(JellyRobotsPlayer, PlayerObject) {
public:
	struct Fields {
		// original scale of each squished node, so it always returns to normal
		std::vector<std::pair<CCNode*, CCPoint>> bases;
	};

	static constexpr int SQUASH_TAG = 7731;

	// UFO: flatten when hitting the ceiling/head, then wobble back like jelly.
	// Can be re-triggered instantly while still squishing (spam friendly).
	void squashUfo() {
		CCNode* nodes[] = { m_iconSprite, m_iconGlow, m_vehicleSprite, m_vehicleGlow };

		// only remember the normal scale when NOT already mid-squish,
		// otherwise we would remember the squished size as "normal"
		bool running = m_iconSprite && m_iconSprite->getActionByTag(SQUASH_TAG);
		if (!running) {
			m_fields->bases.clear();
			for (auto node : nodes) {
				if (!node) continue;
				m_fields->bases.push_back({ node, CCPoint(node->getScaleX(), node->getScaleY()) });
			}
		}

		float width = static_cast<float>(SETTING(double, "UFO Squish Width"));
		float height = static_cast<float>(SETTING(double, "UFO Squish Height"));

		for (auto& [node, base] : m_fields->bases) {
			if (!node) continue;
			node->stopActionByTag(SQUASH_TAG); // restart from current scale, no waiting

			auto down = CCScaleTo::create(0.05f, base.x * width, base.y * height);
			auto up = CCEaseElasticOut::create(CCScaleTo::create(0.4f, base.x, base.y), 0.4f);
			auto seq = CCSequence::create(down, up, nullptr);
			seq->setTag(SQUASH_TAG);
			node->runAction(seq);
		}
	}

	// robots: swing/bird style rotation for robot and spider
	$override void updateRotation(float p0) {
		// master switch: off = completely vanilla rotation
		if (!SETTING(bool, "Enable Robot Rotation")) {
			PlayerObject::updateRotation(p0);
			return;
		}

		if ((m_isRobot or m_isSpider or SETTING(bool, "For all game modes")) and !(m_isOnGround and !SETTING(bool, "Don't care if is On Ground"))) {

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

	// jelly/squish: stop animations when entering ship/ufo
	$override void switchedToMode(GameObjectType p0) {
		// if a UFO squish is half done, put the scale back to normal first
		for (auto& [node, base] : m_fields->bases) {
			if (node && node->getActionByTag(SQUASH_TAG)) {
				node->stopActionByTag(SQUASH_TAG);
				node->setScaleX(base.x);
				node->setScaleY(base.y);
			}
		}
		m_fields->bases.clear();

		if (p0 == GameObjectType::ShipPortal or p0 == GameObjectType::UfoPortal) {
			// 13 and 14 are the action tags used by animatePlatformerJump
			this->m_iconSprite->stopActionByTag(13);
			this->m_iconSprite->stopActionByTag(14);
			this->m_iconGlow->stopActionByTag(13);
			this->m_iconGlow->stopActionByTag(14);
		}
		return PlayerObject::switchedToMode(p0);
	}

	// jelly: animate on bump pads
	$override void bumpPlayer(float p0, int p1, bool p2, GameObject* p3) {
		if (SETTING(bool, "Enable Jelly Cube")) this->animatePlatformerJump(p0);
		PlayerObject::bumpPlayer(p0, p1, p2, p3);
	}
};

// ---------- jelly: animate on game events ----------
#include <Geode/modify/GJBaseGameLayer.hpp>
class $modify(JellyGameLayer, GJBaseGameLayer) {
	$override void gameEventTriggered(GJGameEvent p0, int p1, int p2) {
		GJBaseGameLayer::gameEventTriggered(p0, p1, p2);

		PlayerObject* player = nullptr;
		if (p2 == 1) player = m_player1;
		if (p2 == 2) player = m_player2;
		if (!player) return; // also covers p2 == 0

		bool jelly = SETTING(bool, "Enable Jelly Cube");

		if (jelly) {
			if (p0 == GJGameEvent::NormalJump) player->animatePlatformerJump(1.0f);

			if (p0 == GJGameEvent::PinkOrb) player->animatePlatformerJump(0.950f);
			if (p0 == GJGameEvent::YellowOrb) player->animatePlatformerJump(1.0f);
			if (p0 == GJGameEvent::RedOrb) player->animatePlatformerJump(1.1f);
			if (p0 == GJGameEvent::DropOrb) player->animatePlatformerJump(1.25f);
		}

		if (p0 == GJGameEvent::HitHead) {
			// m_isBird is GD's internal name for the UFO
			if (player->m_isBird and SETTING(bool, "Enable UFO Squish")) {
				static_cast<JellyRobotsPlayer*>(player)->squashUfo();
			}
			else if (jelly) {
				player->animatePlatformerJump(0.7f);
			}
		}
	}
};
