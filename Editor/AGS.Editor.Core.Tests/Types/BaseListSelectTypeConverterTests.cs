using NUnit.Framework;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;

namespace AGS.Types
{
    /// <summary>
    /// The base of the converters of a list of choices (BaseListSelectTypeConverter): a key to its text and
    /// a text back to its key.
    /// </summary>
    [TestFixture]
    public class BaseListSelectTypeConverterTests
    {
        private class ListConverter : BaseListSelectTypeConverter<int, string>
        {
            protected override Dictionary<int, string> GetValueList(ITypeDescriptorContext context)
            {
                return new Dictionary<int, string> { { 1, "First" }, { 2, "Second" } };
            }
        }

        [Test]
        public void AKeyConvertsToItsText()
        {
            Assert.That(new ListConverter().ConvertTo(null, CultureInfo.InvariantCulture, 2, typeof(string)), Is.EqualTo("Second"));
            Assert.That(new ListConverter().ConvertTo(null, CultureInfo.InvariantCulture, 3, typeof(string)), Is.EqualTo("3 [unknown]"));
        }

        // The text was compared with the entries by reference (== on TValue : class): only the list's
        // own string instance was found, a text typed or read from a request was "not found"
        [Test]
        public void ATextConvertsToItsKeyWhateverItsInstance()
        {
            string text = new string("Second".ToCharArray());
            Assert.That(ReferenceEquals(text, "Second"), Is.False);

            Assert.That(new ListConverter().ConvertFrom(null, CultureInfo.InvariantCulture, text), Is.EqualTo(2));
        }

        [Test]
        public void ATextThatIsNoEntryIsNotFound()
        {
            Assert.Throws<InvalidOperationException>(() => new ListConverter().ConvertFrom(null, CultureInfo.InvariantCulture, "Third"));
            Assert.Throws<InvalidOperationException>(() => new ListConverter().ConvertFrom(null, CultureInfo.InvariantCulture, "second"));
        }
    }
}
