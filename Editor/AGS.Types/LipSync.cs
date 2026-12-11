using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Text;
using System.Xml;

namespace AGS.Types
{
    [DefaultProperty("DefaultFrame")]
    public class LipSync
    {
		public const int MAX_LIP_SYNC_FRAMES = 20;

        private LipSyncType _type;
        private int _defaultFrame;
        private string[] _lipSyncCharsForFrame = new string[MAX_LIP_SYNC_FRAMES];

        public LipSync()
        {
            for (int i = 0; i < _lipSyncCharsForFrame.Length; i++)
            {
                _lipSyncCharsForFrame[i] = string.Empty;
            }
            // Set up some defaults
            _lipSyncCharsForFrame[0] = "A/I";
            _lipSyncCharsForFrame[1] = "E";
            _lipSyncCharsForFrame[2] = "O";
            _lipSyncCharsForFrame[3] = "U";
            _lipSyncCharsForFrame[4] = "M/B/P";
            _lipSyncCharsForFrame[5] = "C/D/G/K/N/R/S/Th/Y/Z";
            _lipSyncCharsForFrame[6] = "L";
            _lipSyncCharsForFrame[7] = "F/V";
            _lipSyncCharsForFrame[8] = "W/Q";
        }

        [Description("Is lip-sync enabled in this game?")]
        [Category("Design")]
        [TypeConverter(typeof(EnumTypeConverter))]
        public LipSyncType Type
        {
            get { return _type; }
            set { _type = value; }
        }

        [Description("The default frame to use for letters that are not listed")]
        [Category("Design")]
        public int DefaultFrame
        {
            get { return _defaultFrame; }
            set { _defaultFrame = value; }
        }

        [Browsable(false)]
        public string[] CharactersPerFrame
        {
            get { return _lipSyncCharsForFrame; }
        }

        // The letters of each frame (CharactersPerFrame) as a property of its own, which the property grid and a set reach;
        // Game.agf writes them as CharactersPerFrame, not as these properties (ToXml)
        private const string FRAME_DESCRIPTION = "The letters that show this frame, separated by / (C/D/G/K)";

        [Category("Frames"), DisplayName("Frame 0"), Description(FRAME_DESCRIPTION)]
        public string Frame0 { get { return _lipSyncCharsForFrame[0]; } set { _lipSyncCharsForFrame[0] = value; } }

        [Category("Frames"), DisplayName("Frame 1"), Description(FRAME_DESCRIPTION)]
        public string Frame1 { get { return _lipSyncCharsForFrame[1]; } set { _lipSyncCharsForFrame[1] = value; } }

        [Category("Frames"), DisplayName("Frame 2"), Description(FRAME_DESCRIPTION)]
        public string Frame2 { get { return _lipSyncCharsForFrame[2]; } set { _lipSyncCharsForFrame[2] = value; } }

        [Category("Frames"), DisplayName("Frame 3"), Description(FRAME_DESCRIPTION)]
        public string Frame3 { get { return _lipSyncCharsForFrame[3]; } set { _lipSyncCharsForFrame[3] = value; } }

        [Category("Frames"), DisplayName("Frame 4"), Description(FRAME_DESCRIPTION)]
        public string Frame4 { get { return _lipSyncCharsForFrame[4]; } set { _lipSyncCharsForFrame[4] = value; } }

        [Category("Frames"), DisplayName("Frame 5"), Description(FRAME_DESCRIPTION)]
        public string Frame5 { get { return _lipSyncCharsForFrame[5]; } set { _lipSyncCharsForFrame[5] = value; } }

        [Category("Frames"), DisplayName("Frame 6"), Description(FRAME_DESCRIPTION)]
        public string Frame6 { get { return _lipSyncCharsForFrame[6]; } set { _lipSyncCharsForFrame[6] = value; } }

        [Category("Frames"), DisplayName("Frame 7"), Description(FRAME_DESCRIPTION)]
        public string Frame7 { get { return _lipSyncCharsForFrame[7]; } set { _lipSyncCharsForFrame[7] = value; } }

        [Category("Frames"), DisplayName("Frame 8"), Description(FRAME_DESCRIPTION)]
        public string Frame8 { get { return _lipSyncCharsForFrame[8]; } set { _lipSyncCharsForFrame[8] = value; } }

        [Category("Frames"), DisplayName("Frame 9"), Description(FRAME_DESCRIPTION)]
        public string Frame9 { get { return _lipSyncCharsForFrame[9]; } set { _lipSyncCharsForFrame[9] = value; } }

        [Category("Frames"), DisplayName("Frame 10"), Description(FRAME_DESCRIPTION)]
        public string Frame10 { get { return _lipSyncCharsForFrame[10]; } set { _lipSyncCharsForFrame[10] = value; } }

        [Category("Frames"), DisplayName("Frame 11"), Description(FRAME_DESCRIPTION)]
        public string Frame11 { get { return _lipSyncCharsForFrame[11]; } set { _lipSyncCharsForFrame[11] = value; } }

        [Category("Frames"), DisplayName("Frame 12"), Description(FRAME_DESCRIPTION)]
        public string Frame12 { get { return _lipSyncCharsForFrame[12]; } set { _lipSyncCharsForFrame[12] = value; } }

        [Category("Frames"), DisplayName("Frame 13"), Description(FRAME_DESCRIPTION)]
        public string Frame13 { get { return _lipSyncCharsForFrame[13]; } set { _lipSyncCharsForFrame[13] = value; } }

        [Category("Frames"), DisplayName("Frame 14"), Description(FRAME_DESCRIPTION)]
        public string Frame14 { get { return _lipSyncCharsForFrame[14]; } set { _lipSyncCharsForFrame[14] = value; } }

        [Category("Frames"), DisplayName("Frame 15"), Description(FRAME_DESCRIPTION)]
        public string Frame15 { get { return _lipSyncCharsForFrame[15]; } set { _lipSyncCharsForFrame[15] = value; } }

        [Category("Frames"), DisplayName("Frame 16"), Description(FRAME_DESCRIPTION)]
        public string Frame16 { get { return _lipSyncCharsForFrame[16]; } set { _lipSyncCharsForFrame[16] = value; } }

        [Category("Frames"), DisplayName("Frame 17"), Description(FRAME_DESCRIPTION)]
        public string Frame17 { get { return _lipSyncCharsForFrame[17]; } set { _lipSyncCharsForFrame[17] = value; } }

        [Category("Frames"), DisplayName("Frame 18"), Description(FRAME_DESCRIPTION)]
        public string Frame18 { get { return _lipSyncCharsForFrame[18]; } set { _lipSyncCharsForFrame[18] = value; } }

        [Category("Frames"), DisplayName("Frame 19"), Description(FRAME_DESCRIPTION)]
        public string Frame19 { get { return _lipSyncCharsForFrame[19]; } set { _lipSyncCharsForFrame[19] = value; } }

        public void FromXml(XmlNode node)
        {
            XmlNode lipSyncNode = node.SelectSingleNode("LipSync");
            if (lipSyncNode == null)
                return;

            Type = (LipSyncType)Enum.Parse(typeof(LipSyncType), SerializeUtils.GetElementString(lipSyncNode, "Type"));
            DefaultFrame = Convert.ToInt32(SerializeUtils.GetElementString(lipSyncNode, "DefaultFrame"));
            int nodeIndex = 0;
            foreach (XmlNode frameNode in SerializeUtils.GetChildNodes(lipSyncNode, "Frames"))
            {
                _lipSyncCharsForFrame[nodeIndex] = frameNode.InnerText;
                nodeIndex++;
            }
        }

        public void ToXml(XmlTextWriter writer)
        {
            writer.WriteStartElement("LipSync");
            writer.WriteElementString("Type", Type.ToString());
            writer.WriteElementString("DefaultFrame", DefaultFrame.ToString());
            writer.WriteStartElement("Frames");
            foreach (string lipSyncForFrame in _lipSyncCharsForFrame)
            {
                writer.WriteElementString("CharsForFrame", lipSyncForFrame);
            }
            writer.WriteEndElement();
            writer.WriteEndElement();
        }

    }
}
