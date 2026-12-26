// Copyright (c) .NET Foundation and contributors. All rights reserved. Licensed under the Microsoft Reciprocal License. See LICENSE.TXT file in the project root for full license information.

namespace WixToolsetTest.Data
{
    using WixToolset.Data;
    using Xunit;

    public class CabinetErrorFixture
    {
        [Fact]
        public void MergeCabinetFailurePreservesErrorIdAndActualCause()
        {
            var error = ErrorMessages.CabExtractionFailed("cab.cab", "module.msm", "output", "IOException: synthetic cause");
            Assert.Equal(17, error.Id);
            Assert.Equal(MessageLevel.Error, error.Level);
            Assert.Contains("IOException: synthetic cause", error.ToString());
            Assert.DoesNotContain("lack of available disk space", error.ToString());
        }
    }
}
