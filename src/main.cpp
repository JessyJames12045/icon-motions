// Icon Motions: Jelly Cube + Robots Directional Rotation, plus squish effects and motion blur
// Original mods by lil2kki (github.com/lil2kki/Jelly-Cube and
// github.com/lil2kki/Robots-Directional-Rotation). Keep their credit/license.

#include <_main.hpp>
#include <algorithm>
#include <cmath>

// ---------- PlayerObject hook (rotation + jelly + squish effects) ----------
#include <Geode/modify/PlayerObject.hpp>
class $modify(JellyRobotsPlayer, PlayerObject) {
public:
	struct Fields {
		// original scale of each squished node, so it always returns to normal
		std::vector<std::pair<CCNode*, CCPoint>> bases;
		bool wasOnGround = false;
		double prevVel = 0.0;
		CCSprite* glow = nullptr; // owned by the player's main layer
	};

	static constexpr int SQUASH_TAG = 7731;

	// Generic squish: flatten the given nodes, then wobble back like jelly.
	// Can be re-triggered instantly while still squishing (spam friendly).
	void squishNodes(std::vector<CCNode*> nodes, float width, float height) {
		nodes.erase(std::remove(nodes.begin(), nodes.end(), nullptr), nodes.end());
		if (nodes.empty()) return;

		// only remember the normal scale when NOT already mid-squish,
		// otherwise we would remember the squished size as "normal"
		bool running = nodes[0]->getActionByTag(SQUASH_TAG) != nullptr;
		if (!running) {
			m_fields->bases.clear();
			for (auto node : nodes) {
				m_fields->bases.push_back({ node, CCPoint(node->getScaleX(), node->getScaleY()) });
			}
		}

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

	// UFO squish (settings: UFO Squish Width / Height)
	void squishUfo() {
		float width = static_cast<float>(SETTING(double, "UFO Squish Width"));
		float height = static_cast<float>(SETTING(double, "UFO Squish Height"));
		squishNodes({ m_iconSprite, m_iconGlow, m_vehicleSprite, m_vehicleGlow }, width, height);
	}

	// Robot squish (setting: Robot Squish Height; width follows from it)
	void squishRobot() {
		float height = static_cast<float>(SETTING(double, "Robot Squish Height"));
		float width = 1.f + (1.f - height) * 0.8f;
		squishNodes({ m_robotSprite }, width, height);
	}

	// Cube squish (setting: Cube Squish Height; width follows from it)
	void squishCube() {
		float height = static_cast<float>(SETTING(double, "Cube Squish Height"));
		float width = 1.f + (1.f - height) * 0.8f;
		squishNodes({ m_iconSprite, m_iconGlow }, width, height);
	}


	// soft round white texture (bright centre, smooth fade), made once in code
	static CCTexture2D* glowTexture() {
		static CCTexture2D* tex = nullptr;
		if (tex) return tex;

		constexpr int N = 64;
		static GLubyte data[N * N * 4];
		for (int y = 0; y < N; y++) {
			for (int x = 0; x < N; x++) {
				float dx = (x + 0.5f) / N * 2.f - 1.f;
				float dy = (y + 0.5f) / N * 2.f - 1.f;
				float r = std::sqrt(dx * dx + dy * dy);
				float a = r >= 1.f ? 0.f : std::pow(1.f - r, 2.2f);
				int i = (y * N + x) * 4;
				data[i] = 255;
				data[i + 1] = 255;
				data[i + 2] = 255;
				data[i + 3] = static_cast<GLubyte>(a * 255.f);
			}
		}

		auto t = new CCTexture2D();
		if (!t->initWithData(data, kCCTexture2DPixelFormat_RGBA8888, N, N, CCSize(N, N))) {
			delete t;
			return nullptr;
		}
		tex = t;
		return tex;
	}

	// Player glow: a soft halo behind the icon (cheap, player only)
	void updateGlow() {
		bool on = SETTING(bool, "Enable Player Glow");

		if (!m_fields->glow) {
			if (!on or !m_mainLayer) return; // nothing to do yet
			auto tex = glowTexture();
			if (!tex) return;

			auto g = CCSprite::createWithTexture(tex);
			g->setBlendFunc({ GL_SRC_ALPHA, GL_ONE }); // additive: adds light
			g->setPosition({ 0.f, 0.f });
			m_mainLayer->addChild(g, -1000);
			m_fields->glow = g;
		}

		auto g = m_fields->glow;
		g->setVisible(on);
		if (!on) return;

		// 64 is the texture size, 30 is roughly the size of the icon
		float size = static_cast<float>(SETTING(double, "Glow Size"));
		g->setScale(size * 30.f / 64.f);
		g->setOpacity(static_cast<GLubyte>(255.f * static_cast<float>(SETTING(double, "Glow Intensity"))));
		g->setColor(SETTING(bool, "Glow Uses Player Color") ? m_playerColor1 : ccColor3B{ 255, 255, 255 });
	}

	bool isPlainCube() {
		return !(m_isShip or m_isBall or m_isBird or m_isDart or m_isRobot or m_isSpider or m_isSwing);
	}

	// robots: swing/bird style rotation for robot and spider
	$override void updateRotation(float p0) {
		// per-step contact detection (robot landing + UFO floor/ceiling squish)
		{
			bool grounded = m_isOnGround;
			double vel = m_yVelocity;

			// robot landing squish: the moment the robot touches the ground or a block
			if (m_isRobot and grounded and !m_fields->wasOnGround and SETTING(bool, "Enable Robot Landing Squish")) {
				squishRobot();
			}

			// UFO squish on the level floor and ceiling (the head-hit event only covers blocks).
			// Two signals, either one counts:
			//  1. it just touched the ground
			//  2. it was moving fast and suddenly stopped (hit something above or below)
			// (the game's "hit head" state is NOT used: it also switches on when the UFO only
			//  touches blocks that allow head collision)
			if (m_isBird and SETTING(bool, "Enable UFO Squish") and SETTING(bool, "UFO Squish On Ground And Ceiling")) {
				bool landed = grounded and !m_fields->wasOnGround;
				double before = std::abs(m_fields->prevVel);
				bool stopped = before > 3.0 and std::abs(vel) < before * 0.25;
				if (landed or stopped) squishUfo();
			}

			m_fields->wasOnGround = grounded;
			m_fields->prevVel = vel;
		}

		updateGlow();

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

	// jelly/squish: stop animations when entering ship/ufo
	$override void switchedToMode(GameObjectType p0) {
		// if a squish is half done, put the scale back to normal first
		for (auto& [node, base] : m_fields->bases) {
			if (node and node->getActionByTag(SQUASH_TAG)) {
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
			auto me = static_cast<JellyRobotsPlayer*>(player);

			// m_isBird is GD's internal name for the UFO
			if (player->m_isBird and SETTING(bool, "Enable UFO Squish")) {
				me->squishUfo();
			}
			// robot and cube head-hit squish: never in platformer mode
			else if (player->m_isRobot and !player->m_isPlatformer and SETTING(bool, "Enable Robot Head-Hit Squish")) {
				me->squishRobot();
			}
			else if (me->isPlainCube() and !player->m_isPlatformer and SETTING(bool, "Enable Cube Head-Hit Squish")) {
				me->squishCube();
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
		bool suppressed = false;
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

		// shaders (shader triggers) change the whole picture, which breaks the blur copy,
		// so the blur pauses while a level is using them
		bool shaderActive = SETTING(bool, "Pause Blur During Shaders")
			and m_shaderLayer
			and m_shaderLayer->m_state.m_usesShaders;

		if (!SETTING(bool, "Enable Motion Blur") or shaderActive) {
			// off (or paused): hide any ghost that is still showing
			for (auto g : m_fields->ghost) if (g) g->setVisible(false);

			// wipe the saved frames once, so an old image can't flash back later
			if (!m_fields->suppressed) {
				m_fields->suppressed = true;
				for (auto rt : m_fields->rt) {
					if (!rt) continue;
					rt->beginWithClear(0, 0, 0, 0);
					rt->end();
				}
			}
			return;
		}
		m_fields->suppressed = false;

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
