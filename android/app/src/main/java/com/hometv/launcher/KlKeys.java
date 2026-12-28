package com.hometv.launcher;

/** Kijkluister: een scherm dat ook de cijfers, kleurtoetsen, zender op/neer en mediatoetsen van de afstandsbediening wil. */
interface KlKeys {
    /** @return true als de toets gebruikt is */
    boolean onRemoteKey(int keyCode);
}
