using System;
using System.IO;
using System.Threading;

namespace AGS.Editor
{
    /// <summary>
    /// The stand-in tool: it reads the file of its own name with the extension .lines beside it and does each line in
    /// order. "sleep N" waits N milliseconds; "copy FROM TO" copies a file of the project's folder (the folder of the
    /// game file, its first argument) into the tool's folder; "waitcancel" reads its input until a line "cancel"; "exit
    /// N" ends with that code; "args TO" writes its arguments, one a line, into a file of the tool's folder; any other
    /// line is written to its output, as agsbuild's --json lines are.
    /// </summary>
    public static class FakeTool
    {
        public static int Main(string[] args)
        {
            string self = Environment.ProcessPath;
            string folder = Path.GetDirectoryName(self);
            string lines = Path.Combine(folder, Path.GetFileNameWithoutExtension(self) + ".lines");
            string project = args.Length > 0 ? Path.GetDirectoryName(Path.GetFullPath(args[0])) : folder;
            foreach (string line in File.ReadAllLines(lines))
            {
                string[] words = line.Split(' ', 3);
                switch (words[0])
                {
                    case "sleep":
                        Thread.Sleep(int.Parse(words[1]));
                        break;
                    case "copy":
                        File.Copy(Path.Combine(project, words[1]), Path.Combine(folder, words[2]), true);
                        break;
                    case "args":
                        File.WriteAllLines(Path.Combine(folder, words[1]), args);
                        break;
                    case "waitcancel":
                        string input;
                        while ((input = Console.In.ReadLine()) != null && input.Trim() != "cancel")
                        {
                        }
                        break;
                    case "exit":
                        return int.Parse(words[1]);
                    default:
                        Console.Out.WriteLine(line);
                        Console.Out.Flush();
                        break;
                }
            }
            return 0;
        }
    }
}
