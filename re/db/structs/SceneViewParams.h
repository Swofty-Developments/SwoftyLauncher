// struct: SceneViewParams
// subsystem: render
// size: 0x810  L2 decomp:own capstone disasm 0x140153e8a-0x1401543a3;imm:0x810;xref:0x140153e94
// notes: The scene view params object Render_SceneView_BuildViewParams fills (constructor 0x143be2500, KB Render_Gfx_InitDefaultParamObject). Only the description copy is described here.
struct SceneViewParams {
    /* 0x010 */ CameraDescription camera;     // L2 decomp:own capstone disasm 0x143be0360-0x143be17e6 and 0x140157d90-0x140158a63;xref:0x143be0724,0x14015815c,0x140158164,0x14015818a the callee copies the description here, and the camera updater hands object+0x10 back to it as a description
};
