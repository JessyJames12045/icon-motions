// Jelly Robots: merge of Jelly Cube + Robots Directional Rotation
// Original mods by lil2kki (github.com/lil2kki/Jelly-Cube and
// github.com/lil2kki/Robots-Directional-Rotation). Keep their credit/license.

#include <_main.hpp>

// ---------- jelly: animate on game events ----------
#include <Geode/modify/GJBaseGameLayer.hpp>
class $modify(JellyGameLayer, GJBaseGameLayer) {
	$override void gameEventTriggered(GJGameEvent p0, int p1, int p2) {
		GJBaseGameLayer::gameEventTriggered(p0, p1, p2);

		PlayerObject* player = nullptr;
		if (p2 == 1) player = m_player1;
		if (p2 == 2) player = m_player2;
		if (!player) return; // also covers p2 == 0

		if (p0 == GJGameEvent::NormalJump) player->animatePlatformerJump(1.0f);

		if (p0 == GJGameEvent::PinkOrb) player->animatePlatformerJump(0.950f);
		if (p0 == GJGameEvent::YellowOrb) player->animatePlatformerJump(1.0f);
		if (p0 == GJGameEvent::RedOrb) player->animatePlatformerJump(1.1f);
		if (p0 == GJGameEvent::DropOrb) player->animatePlatformerJump(1.25f);

		if (p0 == GJGameEvent::HitHead) player->animatePlatformerJump(0.7f);
	}
};

// ---------- one PlayerObject hook for both mods ----------
#include <Geode/modify/PlayerObject.hpp>
class $modify(JellyRobotsPlayer, PlayerObject) {

	// robots: swing/bird style rotation for robot and spider
	$override void updateRotation(float p0) {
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

	// jelly: stop jelly animation when entering ship/ufo
	$override void switchedToMode(GameObjectType p0) {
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
		this->animatePlatformerJump(p0);
		PlayerObject::bumpPlayer(p0, p1, p2, p3);
	}
};
