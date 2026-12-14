namespace AGS.Editor
{
    /// <summary>
    /// What a new main background of another size does to a room's masks (the choices of the WinForms editor's
    /// AdjustMasksDialog): empty masks; the old masks kept at an offset, the rest empty; the old masks scaled to the
    /// new size, at an offset. Each by the nearest pixel, as the mask's indices.
    /// </summary>
    public enum MaskAdjustment
    {
        Reset,
        KeepWithOffset,
        Scale,
    }
}
