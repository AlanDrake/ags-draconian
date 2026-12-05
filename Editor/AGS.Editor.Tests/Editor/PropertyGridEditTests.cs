using NUnit.Framework;
using System;
using System.Drawing;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

namespace AGS.Editor
{
    /// <summary>
    /// A value typed into a cell of a PropertyGrid and the save question (GUIController
    /// .QueryWhetherToSaveGameBeforeContinuing): the grid writes it into its object only when the cell
    /// loses the focus, which a closing form does after FormClosing and a menu command not at all, so
    /// GUIController.CommitPropertyGridEdit moves the focus first. A form is shown off the screen; the text
    /// is typed with WM_CHAR, which needs no foreground window.
    /// </summary>
    [TestFixture]
    [Apartment(ApartmentState.STA)]
    public class PropertyGridEditTests
    {
        public class Holder
        {
            public string Name { get; set; }
        }

        [DllImport("user32.dll")]
        private static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);

        private const int WM_CHAR = 0x0102;
        private const int WM_SYSCOMMAND = 0x0112;
        private const int SC_CLOSE = 0xF060;

        private Form _form;
        private Holder _holder;
        private PropertyGrid _grid;

        [SetUp]
        public void SetUp()
        {
            _holder = new Holder { Name = "old" };
            _form = new Form();
            _form.ShowInTaskbar = false;
            _form.StartPosition = FormStartPosition.Manual;
            _form.Location = new Point(-3000, -3000);
            _grid = new PropertyGrid { Dock = DockStyle.Fill, SelectedObject = _holder };
            _form.Controls.Add(_grid);
            _form.Show();
            Application.DoEvents();
        }

        [TearDown]
        public void TearDown()
        {
            _form.Dispose();
        }

        // Selects the cell of Name and types x into it, as a user does; returns the cell's edit control
        private Control TypeIntoTheCell()
        {
            GridItem root = _grid.SelectedGridItem;
            while (root.Parent != null)
            {
                root = root.Parent;
            }
            _grid.SelectedGridItem = root.GridItems.Cast<GridItem>().SelectMany(c => new[] { c }.Concat(c.GridItems.Cast<GridItem>()))
                .First(i => i.Label == "Name");
            Control gridView = _grid.Controls.Cast<Control>().First(c => c.GetType().Name == "PropertyGridView");
            gridView.Focus();
            SendMessage(gridView.Handle, WM_CHAR, (IntPtr)'x', IntPtr.Zero);
            Application.DoEvents();
            Control edit = (Control)gridView.GetType().GetProperty("Edit", BindingFlags.NonPublic | BindingFlags.Instance).GetValue(gridView, null);
            Assert.That(edit.Focused, Is.True, "the cell is being edited");
            Assert.That(edit.Text, Is.EqualTo("x"));
            Assert.That(_holder.Name, Is.EqualTo("old"), "the typed text is not in the object yet");
            return edit;
        }

        [Test]
        public void AClosingFormHasNotCommittedTheCellAtFormClosing()
        {
            TypeIntoTheCell();
            string atClosing = null;
            _form.FormClosing += (s, e) => atClosing = _holder.Name;

            SendMessage(_form.Handle, WM_SYSCOMMAND, (IntPtr)SC_CLOSE, IntPtr.Zero);

            Assert.That(atClosing, Is.EqualTo("old"));
        }

        [Test]
        public void TheCellIsCommittedByMovingTheFocusToItsGrid()
        {
            Control edit = TypeIntoTheCell();

            GUIController.CommitPropertyGridEdit();

            Assert.That(_holder.Name, Is.EqualTo("x"));
            Assert.That(edit.Focused, Is.False);
        }

        [Test]
        public void TheCellIsCommittedInFormClosing()
        {
            TypeIntoTheCell();
            string atClosing = null;
            _form.FormClosing += (s, e) =>
            {
                GUIController.CommitPropertyGridEdit();
                atClosing = _holder.Name;
            };

            SendMessage(_form.Handle, WM_SYSCOMMAND, (IntPtr)SC_CLOSE, IntPtr.Zero);

            Assert.That(atClosing, Is.EqualTo("x"));
        }

        [Test]
        public void NothingHappensWhenTheFocusIsInNoGrid()
        {
            var box = new TextBox { Dock = DockStyle.Top };
            _form.Controls.Add(box);
            box.Focus();
            Application.DoEvents();

            GUIController.CommitPropertyGridEdit();

            Assert.That(box.Focused, Is.True);
            Assert.That(_holder.Name, Is.EqualTo("old"));
        }
    }
}
