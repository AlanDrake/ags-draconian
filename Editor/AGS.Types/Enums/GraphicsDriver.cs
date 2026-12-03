using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Text;

namespace AGS.Types
{
	[DeserializeConvertValueAttribute("DX5", "Software")]
	// The Direct3D 9 driver is gone (PLAN.md 5.17): a project made for it gets Direct3D 11
	[DeserializeConvertValueAttribute("D3D9", "D3D11")]
	public enum GraphicsDriver
	{
		[Description("Software driver")]
		Software,
        [Description("Direct3D 11")]
        D3D11,
		[Description("OpenGL")]
		OpenGL
	}
}
