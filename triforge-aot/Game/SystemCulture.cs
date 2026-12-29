using System.Globalization;
using System.Linq;

namespace Triforge;

/// <summary>
/// The system's language decides how a program writes its numbers and its dates, and some languages write them with other
/// characters: a minus that is not the "-" of the keyboard (Swedish, Norwegian, Finnish, Hebrew...), another calendar's year (Thai,
/// Arabic, Persian). What is written so in a file, or between two steps of a work, is not read back. Every program of
/// Triforge calls <see cref="Settle"/> first: the plain minus and our calendar, all the rest as the system has it (the mods too).
/// The same file is built into the game and the launcher.
/// </summary>
internal static class SystemCulture
{
    /// <param name="tried">A test's: as if the system were in that language ("sv-SE"; --TF_CULTURE).</param>
    public static void Settle(string tried = null)
    {
        var culture = (CultureInfo)(tried is { Length: > 0 } ? new CultureInfo(tried, false) : CultureInfo.CurrentCulture).Clone();
        culture.NumberFormat.NegativeSign = "-";
        if (culture.Calendar is not GregorianCalendar && culture.OptionalCalendars.OfType<GregorianCalendar>().FirstOrDefault() is { } ours)
            culture.DateTimeFormat.Calendar = ours;
        CultureInfo.CurrentCulture = CultureInfo.DefaultThreadCurrentCulture = culture;
    }
}
