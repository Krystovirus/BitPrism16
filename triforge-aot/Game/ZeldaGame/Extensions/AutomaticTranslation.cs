using static Triforge.ZeldaGame.Ram;

namespace Triforge.ZeldaGame;

/// <summary>
/// Port (option "Automatic translation", Features.kFeatures0_AutomaticTranslation): once Link has the Book of Mudora he reads
/// the ancient texts with A, whatever item he has equipped: the Master Sword's pedestal, the Desert Palace's stone and the
/// tablets of Ether and Bombos. The rest is the game's, as when he uses the book there: the palace opens, the tablets still
/// ask for the Master Sword. Only, once the palace is open A shows its text without another prayer. Used from the item box,
/// the book works as before.
/// </summary>
public static class AutomaticTranslation
{
    /// <summary>Link reads that sprite's text with A as with the book (its own code has checked where he stands).</summary>
    public static bool Reads(int k) => (Features.enhanced_features0 & Features.kFeatures0_AutomaticTranslation) != 0 &&
        link_item_book_of_mudora != 0 && Sprite.Sprite_PressedA(k);
}
