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

// ---------- motion blur: whole-screen frame blending ----------
// Every frame the level is drawn into a texture. On the next frame that texture
// is drawn on top of the screen, semi-transparent, which leaves smooth trails.
// Two textures are swapped back and forth so we never read and write the same one.
#include <Geode/modify/PlayLayer.hpp>
class $modify(BlurPlayLayer, PlayLayer) {
public:
	struct Fields {
		CCRenderTexture* rt[2] = { nullptr, nullptr };
		CCSprite* ghost[2] = { nullptr, nullptr };
		int cur = 0;
		~Fields() {
			CC_SAFE_RELEASE(rt[0]);
			CC_SAFE_RELEASE(rt[1]);
		}
	};

	void setupBlur() {
		auto size = CCDirector::get()->getWinSize();
		for (int i = 0; i < 2; i++) {
			auto rt = CCRenderTexture::create(static_cast<int>(size.width), static_cast<int>(size.height));
			if (!rt) return;
			rt->retain();
			m_fields->rt[i] = rt;

			auto ghost = CCSprite::createWithTexture(rt->getSprite()->getTexture());
			ghost->setFlipY(true); // render textures come out upside down
			ghost->setPosition({ size.width / 2, size.height / 2 });
			ghost->setScaleX(size.width / ghost->getContentSize().width);
			ghost->setScaleY(size.height / ghost->getContentSize().height);
			ghost->setVisible(false);
			this->addChild(ghost, 1000);
			m_fields->ghost[i] = ghost;
		}

		// keep buttons/text above the blur, so the UI is never smeared
		if (m_uiLayer and m_uiLayer->getParent() == this) {
			this->reorderChild(m_uiLayer, 1001);
		}
	}

	$override void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);

		if (!SETTING(bool, "Enable Motion Blur")) {
			// switched off: hide any ghost that is still showing
			for (auto g : m_fields->ghost) if (g) g->setVisible(false);
			return;
		}

		if (!m_fields->rt[0]) setupBlur();
		if (!m_fields->rt[0] or !m_fields->rt[1]) return;

		int cur = m_fields->cur;
		int prev = 1 - cur;

		// show last frame on top of this one, hide the one we are about to write into
		m_fields->ghost[cur]->setVisible(false);
		m_fields->ghost[prev]->setVisible(true);
		m_fields->ghost[prev]->setOpacity(static_cast<GLubyte>(255.f * static_cast<float>(SETTING(double, "Motion Blur Strength"))));

		// remember this frame (including the faded last frame) for next time
		// UI (buttons, debug text, pause button) is left out of the saved frame,
		// so only the level itself gets blurred
		bool uiWasVisible = m_uiLayer ? m_uiLayer->isVisible() : false;
		if (m_uiLayer) m_uiLayer->setVisible(false);

		m_fields->rt[cur]->beginWithClear(0, 0, 0, 0);
		this->visit();
		m_fields->rt[cur]->end();

		if (m_uiLayer) m_uiLayer->setVisible(uiWasVisible);

		m_fields->cur = prev;
	}
};
