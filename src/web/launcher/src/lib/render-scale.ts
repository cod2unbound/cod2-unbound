/** How much of the display's size the game draws its 3D picture with, in percent. The steps are the desktop's and
 * GameLaunch.settings takes no other. */
export const renderScales: ReadonlyArray<number> = [100, 85, 75, 67, 50]
export const scaleName = (scale: number): string => (scale === 100 ? "Full" : `${scale}%`)
/** The one offered after a match that ran slowly. */
export const slowScale = 75
