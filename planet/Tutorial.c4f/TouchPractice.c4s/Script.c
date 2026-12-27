/*-- Practise touch controls --*/

/* Teaches the gestures one by one. Every step ends by itself once the player has done what it asks for.
   At the end, the player digs gold out of the hill and loads it into the lorry. */

#strict 2

static const PRACTICE_Move = 0, PRACTICE_Jump = 1, PRACTICE_Dig = 2, PRACTICE_Collect = 3, PRACTICE_Throw = 4,
             PRACTICE_Grab = 5, PRACTICE_Load = 6, PRACTICE_View = 7, PRACTICE_Gold = 8;
static const PRACTICE_GoldCount = 3;

// Time in ticks of the effect, which is called 12 times a second
static g_iStep, g_iTime, g_iDoneTime, g_iCount, g_iLastRocks, g_pLorry;

func Initialize()
{
	Music("Frontend", 1);
	MusicLevel(30);
	ProvideGold();
	SetNextMission("Tutorial.c4f\\Tutorial01.c4s", "$BtnNextTutorial$", "$BtnNextTutorialDesc$");
	return true;
}

func InitializePlayer(int iPlr)
{
	SetPosition(120, 285, GetCrew(iPlr));
	SetTutorialMessagePos(MSG_Top | MSG_HCenter | MSG_WidthRel, 0, 60, 50);
	SetFoW(false, iPlr);
	StartStep(PRACTICE_Move);
	AddEffect("Practice", 0, 1, 3);
	return true;
}

global func StartStep(int iStep)
{
	g_iStep = iStep;
	g_iTime = g_iDoneTime = g_iCount = 0;
	g_iLastRocks = -1;
	RemoveArrow();
	TutorialMessage([
		"$TxtMove$", "$TxtJump$", "$TxtDig$", "$TxtCollect$", "$TxtThrow$", "$TxtGrab$", "$TxtLoad$", "$TxtView$", "$TxtGold$"
	][iStep]);
	if (iStep == PRACTICE_Collect) ProvideRock(GetCursor());
	if (iStep == PRACTICE_Throw && !ContentsCount(ROCK, GetCursor())) CreateContents(ROCK, GetCursor());
	if (iStep == PRACTICE_Grab) SetArrowToObj(ProvideLorry());
}

global func ProvideLorry()
{
	if (!g_pLorry) g_pLorry = CreateObject(LORY, 560, 298, NO_OWNER);
	return g_pLorry;
}

global func ProvideGold()
{
	for (var i = ObjectCount(GOLD); i < PRACTICE_GoldCount; ++i)
		CreateObject(GOLD, 725 + 25 * i, 262 - 8 * (i % 2), NO_OWNER);
}

// The arrow shows the next rock. There is a new one if the others are out of reach.
global func ProvideRock(object pClonk)
{
	var pRock = FindObject2(Find_ID(ROCK), Find_NoContainer(), Find_Distance(250, GetX(pClonk), GetY(pClonk)), Sort_Distance(GetX(pClonk), GetY(pClonk)));
	if (!pRock)
	{
		// Behind the Clonk, which may still stand in the hole it dug
		var iX = GetX(pClonk) + 90 - 180 * GetDir(pClonk);
		iX = BoundBy(iX, 60, 650);
		// On the ground, because the arrow stays where the rock is now
		var iY = 200;
		while (iY < 340 && !GBackSolid(iX, iY)) ++iY;
		pRock = CreateObject(ROCK, iX, iY, NO_OWNER);
	}
	SetArrowToObj(pRock);
}

global func FxPracticeTimer()
{
	var pClonk = GetCursor();
	if (!pClonk) return;
	++g_iTime;
	if (g_iDoneTime)
	{
		// Let the player see the result before the next step.
		if (g_iTime < g_iDoneTime + 15) return;
		if (g_iStep < PRACTICE_Gold) return StartStep(g_iStep + 1);
		if (g_iTime == g_iDoneTime + 15) TutorialMessage("$TxtDone$");
		if (g_iTime < g_iDoneTime + 80) return;
		GameOver();
		return -1;
	}
	if (!IsStepDone(pClonk)) return;
	g_iDoneTime = g_iTime;
	RemoveArrow();
	Sound("Applause", 1);
}

global func IsStepDone(object pClonk)
{
	var iRocks = ContentsCount(ROCK, pClonk), iBefore = g_iLastRocks;
	g_iLastRocks = iRocks;
	if (g_iStep == PRACTICE_Move) return Abs(GetX(pClonk) - 120) > 70;
	if (g_iStep == PRACTICE_Jump) return GetAction(pClonk) == "Jump";
	if (g_iStep == PRACTICE_Dig) return GetAction(pClonk) == "Dig" && ++g_iCount > 8;
	if (g_iStep == PRACTICE_Collect)
	{
		if (iRocks) return true;
		if (!(g_iTime % 24)) ProvideRock(pClonk);
		return false;
	}
	// Dropping does not count.
	if (g_iStep == PRACTICE_Throw)
	{
		if (GetAction(pClonk) == "Throw" || GetAction(pClonk) == "JumpThrow") return true;
		if (!iRocks) RemoveArrowOrFind(pClonk);
		else RemoveArrow();
		return false;
	}
	if (g_iStep == PRACTICE_Grab) return IsHoldingLorry(pClonk);
	if (g_iStep == PRACTICE_Load)
	{
		if (iBefore > iRocks && ContentsCount(ROCK, ProvideLorry())) return true;
		if (!iRocks) RemoveArrowOrFind(pClonk);
		else if (!IsHoldingLorry(pClonk)) SetArrowToObj(ProvideLorry());
		else RemoveArrow();
		return false;
	}
	// Only time to read and to try it. An open menu covers the message.
	if (g_iStep == PRACTICE_View) return !GetMenu(pClonk) && ++g_iCount > 130;
	return IsGoldLoaded(pClonk);
}

global func RemoveArrowOrFind(object pClonk)
{
	if (!(g_iTime % 24)) ProvideRock(pClonk);
}

global func IsHoldingLorry(object pClonk)
{
	return GetAction(pClonk) == "Push" && GetActionTarget(0, pClonk) == ProvideLorry();
}

global func IsGoldLoaded(object pClonk)
{
	var iLoaded = ContentsCount(GOLD, ProvideLorry());
	if (iLoaded != g_iCount && iLoaded) Message("$TxtGoldLoaded$", ProvideLorry(), iLoaded, PRACTICE_GoldCount);
	g_iCount = iLoaded;
	if (iLoaded >= PRACTICE_GoldCount) return true;
	// The round can always be won, even if something got lost.
	if (!(g_iTime % 60)) ProvideGold();
	// Show where to go: to the next nugget, or to the lorry with it
	var pTarget = ProvideLorry();
	if (!ContentsCount(GOLD, pClonk))
	{
		var pGold = FindObject2(Find_ID(GOLD), Find_NoContainer(), Sort_Distance(GetX(pClonk), GetY(pClonk)));
		if (pGold) pTarget = pGold;
	}
	SetArrowToObj(pTarget);
	return false;
}
