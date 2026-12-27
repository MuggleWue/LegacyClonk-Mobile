/* Stage for the animated scenes of the touch gestures in the help.
   tools/help/record_gestures.py adds PrepareScene and PlayScene, touches the screen and records it. */

#strict 2

static g_pClonk, g_iGround, g_iTime;

func InitializePlayer(int iPlr)
{
	g_pClonk = GetCrew(iPlr);
	SetName("", g_pClonk);
	AddEffect("PlayScene", 0, 1, 1);
	Schedule("GameCall(\"PrepareScene\")", 10);
	return true;
}

// Puts the Clonk on the stage
global func Scene(int iX, int iDir)
{
	SetPosition(iX, g_iGround - 10, g_pClonk);
	SetXDir(0, g_pClonk);
	SetYDir(0, g_pClonk);
	SetAction("Walk", g_pClonk);
	SetComDir(COMD_Stop, g_pClonk);
	SetDir(iDir, g_pClonk);
}

global func Put(id idDef, int iX, int iY)
{
	return CreateObject(idDef, iX, g_iGround + 2 - iY, GetOwner(g_pClonk));
}

// Trees behind the scene, which do not grow any more
global func Backdrop(id idTree, int iX)
{
	var pTree = Put(idTree, iX);
	SetCategory(C4D_StaticBack, pTree);
	return pTree;
}

// While the Clonk digs, the scene can stand in for the finger that cannot be recorded.
global func FxPlaySceneTimer(object pTarget, int iEffectNumber, int iTime)
{
	if (GetAction(g_pClonk) == "Dig") ++g_iTime;
	if (g_iTime) GameCall("PlayScene", g_iTime);
}
