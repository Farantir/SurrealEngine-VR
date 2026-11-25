#include "Precomp.h"
#include "VRPlayerInput.h"
#include "VRHands.h"
#include "VRWheel.h"
#include "Engine.h"
#include "GameWindow.h"
#include "LauncherSettings.h"
#include "Packages/Engine/UConsole.h"
#include "Packages/Engine/UViewport.h"
#include "Packages/Engine/Actors/Pawn/UPlayerPawn.h"
#include "Packages/Engine/Actors/Inventory/UWeapon.h"
#include "Packages/Extension/Windows/TabGroup/URootWindow.h"
#include "Math/coords.h"
#include <cmath>

namespace
{
	// Snap turn fires past the first value and re-arms once the stick is back inside the second; the gap
	// stops a stick resting near the threshold from turning repeatedly.
	const float SnapTurnFireThreshold = 0.7f;
	const float SnapTurnRearmThreshold = 0.4f;

	// Jump (up) / crouch (down) on the turn stick. Higher than snap turn so a diagonal flick meant as a
	// turn does not also jump.
	const float JumpCrouchFireThreshold = 0.8f;
	const float JumpCrouchRearmThreshold = 0.5f;

	const float DegreesToRotatorUnits = 65536.0f / 360.0f;

	// Half a metre of head movement in one frame can only be tracking jumping, not the player walking.
	const float TrackingJumpThreshold = 0.5f * MetersToUnrealUnits;

	// A fully deflected stick equals a held movement key: InputEvent's press delta (20) times the stock
	// "Axis aBaseY Speed=+300.0". The pawn's GroundSpeed clamps the top speed anyway.
	const float MoveAxisScale = 300.0f * 20.0f;

	// The flat heading of a direction as (forward, right) in the pawn's frame. Play space is anchored to
	// the camera rotation, so a pose's local XY is already pawn-relative. False when the direction is too
	// close to vertical to have a heading.
	bool FlattenHeading(const vec3& direction, vec2& outHeading)
	{
		vec2 flat(direction.x, direction.y);
		float lengthSquared = dot(flat, flat);
		if (lengthSquared < 0.01f)
			return false;
		outHeading = flat / std::sqrt(lengthSquared);
		return true;
	}

	// Buttons land on IK_Joy1..IK_Joy14, hand-major.
	EInputKey ButtonToKey(int hand, int button)
	{
		return (EInputKey)(IK_Joy1 + hand * VRSubsystem::ButtonCount + button);
	}

	// Jump and crouch come from the stick, but InputEvent's release path cleans up by key, so they borrow
	// the two Joy keys left over after the buttons. VR binds those to nothing.
	const EInputKey JumpSyntheticKey = IK_Joy15;
	const EInputKey CrouchSyntheticKey = IK_Joy16;

	static_assert(VRSubsystem::HandCount * VRSubsystem::ButtonCount <= IK_Joy15 - IK_Joy1,
		"Too many VR buttons: they would run into the keys reserved for jump/crouch");

	UPlayerPawn* LocalPlayer()
	{
		return engine->viewport ? UObject::TryCast<UPlayerPawn>(engine->viewport->Actor()) : nullptr;
	}
}

bool VRPlayerInput::IsMenuOpen()
{
	return engine->console && engine->console->bNoDrawWorld();
}

void VRPlayerInput::ApplyKeybindings()
{
	const auto& commands = LauncherSettings::Get().VR.ButtonCommands;
	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		for (int button = 0; button < VRSubsystem::ButtonCount; button++)
			engine->keybindings[Engine::keynames[ButtonToKey(hand, button)]] = commands[hand][button];
	}
	engine->keybindings[Engine::keynames[JumpSyntheticKey]] = "";
	engine->keybindings[Engine::keynames[CrouchSyntheticKey]] = "";
}

int VRPlayerInput::WeaponHandIndex()
{
	return VRSettings::HandIndex(LauncherSettings::Get().VR.WeaponHand);
}

int VRPlayerInput::MovementHand() const
{
	return VRSettings::HandIndex(LauncherSettings::Get().VR.MovementHand);
}

void VRPlayerInput::Tick(float timeElapsed)
{
	// Cleared first, so the view is only ever restored on a frame UpdateAim redirected aim
	AimAnchorValid = false;
	CurrentAimRay.Valid = false;

	UpdateHeightCalibration();

	// Turning and aim go before the buttons: a trigger press fires synchronously from the button path, and
	// that shot must already leave along the hand. Turning first so the aim anchor includes this frame's turn.
	// Not while a wheel is up: the hand is picking an entry, not aiming.
	if (LocalPlayer() && !IsMenuOpen() && !wheel->IsOpen())
	{
		UpdateTurning(timeElapsed);
		UpdateAim();
	}

	// Through the key binding path, so the console and menus get first refusal like with a keyboard
	UpdateButtons();

	if (!LocalPlayer())
		return;

	// Re-read after the buttons, which may have toggled the menu. The console swallows keyboard movement
	// while a menu is up, but the stick writes the axes directly, so it has to be gated here. The axes are
	// absolute, so they are still written (as zero) every frame.
	bool menuOpen = IsMenuOpen();
	UpdateMovement(!menuOpen);
	if (menuOpen)
		ReleaseStickAction();
	else
		UpdateJumpCrouch();

	wheel->Tick(LocalPlayer());

	// Watches the weapon rather than the trigger, so held-trigger auto fire buzzes too
	if (!wheel->IsOpen())
		UpdateFireHaptics();

	// Keeps running behind the menu, or the body would be yanked to the head once the menu closes.
	UpdateRoomScale();
}

void VRPlayerInput::UpdateButtons()
{
	const auto& settings = LauncherSettings::Get().VR;
	const int pointerHand = VRSettings::HandIndex(settings.MenuPointerHand);
	bool menuOpen = IsMenuOpen();
	if (menuOpen)
		wheel->Close();
	for (int hand = 0; hand < VRSubsystem::HandCount; hand++)
	{
		const VRSubsystem::ControllerState& controller = vr->GetController(hand);
		for (int button = 0; button < VRSubsystem::ButtonCount; button++)
		{
			bool isDown = controller.Buttons[button];
			if (isDown == ButtonWasDown[hand][button])
				continue;
			ButtonWasDown[hand][button] = isDown;
			EInputType type = isDown ? IST_Press : IST_Release;

			// While the menu is up, the pointer hand's trigger is the left mouse button (VRMenu moves the cursor)
			if (hand == pointerHand && button == VRSubsystem::Button_Trigger)
			{
				if (isDown)
					PointerTriggerIsMenuClick = menuOpen;
				if (PointerTriggerIsMenuClick)
				{
					// Native root window menus (Deus Ex) take the click through their window events
					if (engine->dxRootWindow)
					{
						if (isDown)
							engine->dxRootWindow->OnWindowMouseDown(Point(0.0, 0.0), IK_LeftMouse);
						else
							engine->dxRootWindow->OnWindowMouseUp(Point(0.0, 0.0), IK_LeftMouse);
					}
					else
					{
						engine->InputEvent(IK_LeftMouse, type);
					}
					continue;
				}
			}

			// The wheel's hand is busy picking an entry, whatever its trigger and trackpad are bound to
			if ((button == VRSubsystem::Button_Trigger || button == VRSubsystem::Button_Trackpad) && wheel->IsOpen() && wheel->GetHand() == hand)
				continue;

			const std::string& command = settings.ButtonCommands[hand][button];
			if (command == "OpenMenu")
			{
				engine->InputEvent(IK_Escape, type);
				continue;
			}
			if (command == "RecalibrateHeight")
			{
				if (isDown)
					RecalibrateHeight();
				continue;
			}
			if (command == "OpenWeaponWheel" || command == "OpenItemWheel")
			{
				if (isDown)
					wheel->OpenFor(hand, LocalPlayer(), command == "OpenWeaponWheel");
				else
					wheel->Commit(hand, LocalPlayer());
				continue;
			}

			engine->InputEvent(ButtonToKey(hand, button), type);
		}
	}
}

void VRPlayerInput::UpdateMovement(bool allowStick)
{
	const auto& settings = LauncherSettings::Get().VR;
	UPlayerPawn* player = LocalPlayer();

	float deadzone = settings.StickDeadzone;
	vec2 stick = allowStick ? vr->GetController(MovementHand()).Thumbstick : vec2(0.0f);
	if (dot(stick, stick) < deadzone * deadzone)
		stick = vec2(0.0f);

	// Controller mode falls back to the head when that controller is not tracked, so putting a controller
	// down does not leave the player stuck.
	const VRSubsystem::ControllerState& aimController = vr->GetController(VRSettings::HandIndex(settings.MovementDirectionHand));
	vec2 heading = vec2(0.0f);
	bool haveHeading = false;
	if (settings.MovementReference == VRMovementReference::Controller && aimController.PoseValid)
		haveHeading = FlattenHeading(aimController.Forward, heading);
	if (!haveHeading && vr->GetHead().Valid)
		haveHeading = FlattenHeading(vr->GetHead().Forward, heading);

	float forward = 0.0f;
	float strafe = 0.0f;
	if (player->Physics() == PHYS_Swimming)
	{
		// Swimming moves along ViewRotation instead of the body Rotation, so map the stick straight on
		forward = stick.y * MoveAxisScale;
		strafe = stick.x * MoveAxisScale;
	}
	else if (haveHeading)
	{
		const vec2 headingRight(-heading.y, heading.x);
		const vec2 move = (heading * stick.y + headingRight * stick.x) * MoveAxisScale;
		forward = move.x;
		strafe = move.y;
	}

	// Written absolutely on top of the keyboard's contribution, never accumulated
	auto keyboardAxis = [](const char* name)
	{
		auto it = engine->activeInputAxes.find(name);
		return it != engine->activeInputAxes.end() ? it->second.Value : 0.0f;
	};

	// aStrafe, not aBaseX: aBaseX is the turn axis
	player->aBaseY() = keyboardAxis("aBaseY") + forward;
	player->aStrafe() = keyboardAxis("aStrafe") + strafe;
}

void VRPlayerInput::UpdateTurning(float timeElapsed)
{
	const auto& settings = LauncherSettings::Get().VR;
	if (settings.TurnMode == VRTurnMode::Off)
		return;

	float stickX = vr->GetController(TurnHand()).Thumbstick.x;

	int deltaYaw = 0;
	if (settings.TurnMode == VRTurnMode::Snap)
	{
		if (std::fabs(stickX) >= SnapTurnFireThreshold && SnapTurnArmed)
		{
			deltaYaw = (int)std::lround(settings.SnapTurnDegrees * DegreesToRotatorUnits);
			if (stickX < 0.0f)
				deltaYaw = -deltaYaw;
			SnapTurnArmed = false;
		}
		else if (std::fabs(stickX) <= SnapTurnRearmThreshold)
		{
			SnapTurnArmed = true;
		}
	}
	else if (std::fabs(stickX) >= settings.StickDeadzone)
	{
		deltaYaw = (int)std::lround(stickX * settings.SmoothTurnDegreesPerSecond * timeElapsed * DegreesToRotatorUnits);
	}

	// ViewRotation, like the mouse: PlayerPawn.UpdateRotation adds to it and copies it onto the body
	if (deltaYaw != 0)
	{
		UPlayerPawn* player = LocalPlayer();
		player->ViewRotation().Yaw = (player->ViewRotation().Yaw + deltaYaw) & 0xffff;
	}
}

void VRPlayerInput::UpdateAim()
{
	// Nothing to aim without a weapon; ViewRotation then keeps the body yaw and nothing is restored
	UPlayerPawn* player = LocalPlayer();
	UWeapon* weapon = player->Weapon();
	if (!weapon)
		return;

	// Shots go exactly where the hand points: script AdjustAim does no target snapping at MyAutoAim >= 1
	player->MyAutoAim() = 1.0f;

	const VRSubsystem::ControllerState& controller = vr->GetController(WeaponHandIndex());
	if (!controller.PoseValid)
		return;

	// The controller is relative to the play space, which follows the body yaw; the headset adds pitch on
	// top in the renderer, so the anchor is yaw only.
	AimAnchor = Rotator(0, player->ViewRotation().Yaw & 0xffff, 0);
	AimAnchorValid = true;

	Coords anchorCoords = Coords::Rotation(AimAnchor);
	const vec3 f = controller.Forward;
	vec3 worldForward = anchorCoords.XAxis * f.x + anchorCoords.YAxis * f.y + anchorCoords.ZAxis * f.z;

	// AdjustAim reads vector(ViewRotation). Roll means nothing to a fire direction.
	Rotator aim = Rotator::FromVector(worldForward);
	aim.Roll = 0;
	player->ViewRotation() = aim;

	// Script spawns shots at Owner.Location + CalcDrawOffset() + FireOffset (in ViewRotation axes), i.e. at
	// the pawn's eye. Solve FireOffset so they start at the hand instead. FireOffset is only written by
	// setHand on bring-up, so a per-frame write survives to the shot.
	const VRHands::HandPose& hand = hands->GetHand(WeaponHandIndex());
	if (hand.Valid)
	{
		Coords aimCoords = Coords::Rotation(aim);

		// Inventory.CalcDrawOffset, client branch: (0.01 * PlayerViewOffset) >> ViewRotation + EyeHeight * up + weapon bob
		vec3 pvo = weapon->PlayerViewOffset() * 0.01f;
		vec3 drawOffset = aimCoords.XAxis * pvo.x + aimCoords.YAxis * pvo.y + aimCoords.ZAxis * pvo.z;
		drawOffset.z += player->EyeHeight();
		float bobDamping = weapon->BobDamping();
		vec3 walkBob = player->WalkBob();
		vec3 weaponBob = walkBob * bobDamping;
		weaponBob.z = (0.45f + 0.55f * bobDamping) * walkBob.z;
		drawOffset += weaponBob;

		vec3 fireOffsetWorld = hand.Position - player->Location() - drawOffset;
		weapon->FireOffset() = vec3(
			dot(fireOffsetWorld, aimCoords.XAxis),
			dot(fireOffsetWorld, aimCoords.YAxis),
			dot(fireOffsetWorld, aimCoords.ZAxis));

		// Through the native body of the script Trace that Pawn.TraceShot calls, so the indicator follows
		// the shot's own trace. Once per frame, not per eye.
		vec3 rayEnd = hand.Position + worldForward * AimTraceRangeUU;
		vec3 hitLocation, hitNormal;
		UObject* hitActor = player->Trace(hitLocation, hitNormal, rayEnd, hand.Position, true, vec3(0.0f));
		CurrentAimRay.Origin = hand.Position;
		CurrentAimRay.Direction = worldForward;
		CurrentAimRay.Valid = true;
		CurrentAimRay.Hit = hitActor != nullptr;
		CurrentAimRay.Length = CurrentAimRay.Hit ? length(hitLocation - hand.Position) : AimTraceRangeUU;
	}

	// PlayerWalking's stair-look block would otherwise drag the aim pitch back towards level
	player->bLook() = 1;
}

void VRPlayerInput::UpdateFireHaptics()
{
	UWeapon* weapon = LocalPlayer()->Weapon();
	if (!weapon)
	{
		// A re-drawn weapon's carried-over count is not a fresh shot
		LastFlashWeapon = nullptr;
		LastFlashCount = -1;
		return;
	}

	int flash = weapon->FlashCount();
	if (weapon == LastFlashWeapon && flash != LastFlashCount)
		vr->Haptic(WeaponHandIndex(), 0.5f);
	LastFlashWeapon = weapon;
	LastFlashCount = flash;
}

void VRPlayerInput::OverrideViewAfterCalcView()
{
	if (!AimAnchorValid)
		return;
	AimAnchorValid = false;

	UPlayerPawn* player = LocalPlayer();
	if (!player)
		return;

	// The camera so the world does not swing with the gun, ViewRotation so the next turn advances the body
	// yaw, and Rotation because ground movement is oriented by it.
	engine->CameraRotation = AimAnchor;
	player->ViewRotation() = AimAnchor;
	player->Rotation() = AimAnchor;
}

void VRPlayerInput::ReleaseStickAction()
{
	if (StickActionHeld == StickAction::None)
		return;

	// Released by key: InputEvent's release path clears every button and axis that key set, which undoes
	// both halves of the alias.
	engine->InputEvent(StickActionHeld == StickAction::Jump ? JumpSyntheticKey : CrouchSyntheticKey, IST_Release);
	StickActionHeld = StickAction::None;
}

void VRPlayerInput::UpdateJumpCrouch()
{
	float stickY = vr->GetController(TurnHand()).Thumbstick.y;

	StickAction wanted = StickAction::None;
	if (std::fabs(stickY) >= JumpCrouchFireThreshold)
		wanted = stickY > 0.0f ? StickAction::Jump : StickAction::Crouch;

	// Jump is one action per flick; crouch is held for as long as the stick is
	if (std::fabs(stickY) <= JumpCrouchRearmThreshold)
		JumpArmed = true;

	if (wanted == StickActionHeld)
		return;

	ReleaseStickAction();

	if (wanted == StickAction::None || (wanted == StickAction::Jump && !JumpArmed))
		return;

	// Drive the whole alias ("Jump | Axis aUp Speed=+300.0", "Button bDuck | Axis aUp Speed=-300.0") the
	// way a key press would; aUp is what moves the pawn in water and on ladders.
	auto alias = engine->inputAliases.find(wanted == StickAction::Jump ? "Jump" : "Duck");
	if (alias == engine->inputAliases.end())
		return;

	engine->InputCommand(alias->second, wanted == StickAction::Jump ? JumpSyntheticKey : CrouchSyntheticKey, 20);
	StickActionHeld = wanted;
	if (wanted == StickAction::Jump)
		JumpArmed = false;
}

void VRPlayerInput::UpdateRoomScale()
{
	if (!LauncherSettings::Get().VR.RoomScaleMovement)
		return;

	const VRSubsystem::HeadPose& head = vr->GetHead();
	if (!head.Valid)
		return;

	vec2 headXY(head.Position.x, head.Position.y);
	if (!HasHeadReference)
	{
		// Adopt the first pose; the standing offset from the play space origin is not a step
		AppliedHeadXY = headXY;
		HasHeadReference = true;
		return;
	}

	// Advanced even if the move is blocked: the view then stops with the pawn at a wall, and stepping
	// back brings the pawn along again.
	vec2 deltaLocal = headXY - AppliedHeadXY;
	AppliedHeadXY = headXY;

	float distSquared = dot(deltaLocal, deltaLocal);
	if (distSquared < 0.0001f || distSquared > TrackingJumpThreshold * TrackingJumpThreshold)
		return;

	// Play space follows the camera's yaw (not its pitch, which must not turn a step into a climb)
	Coords yawCoords = Coords::Rotation(Rotator(0, engine->CameraRotation.Yaw, 0));
	vec3 deltaWorld = yawCoords.XAxis * deltaLocal.x + yawCoords.YAxis * deltaLocal.y;
	engine->viewport->Actor()->MoveSmooth(deltaWorld);
}

void VRPlayerInput::UpdateHeightCalibration()
{
	const VRSubsystem::HeadPose& head = vr->GetHead();
	if (!head.Valid || HasHeadZReference)
		return;

	HeadZOffset = head.Position.z;
	HasHeadZReference = true;
}
