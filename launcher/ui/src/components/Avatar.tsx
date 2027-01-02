const steveRows = ['HhHHHHhH', 'HHHhHHHH', 'HSSSSSSH', 'SSSSSSSS', 'SWBSSBWS', 'SSSssSSS', 'SDMMMMDS', 'SDDDDDDS'];
const stevePalette: Record<string, string> = { H: '#462b1a', h: '#603c23', S: '#c68662', s: '#b07252', W: '#fafafa', B: '#403c96', M: '#78463c', D: '#5e3a28' };
const stevePixels = steveRows.flatMap((row, y) => [...row].map((pixel, x) => `<rect x="${x}" y="${y}" width="1" height="1" fill="${stevePalette[pixel]}"/>`)).join('');
const steveFace = `data:image/svg+xml,${encodeURIComponent(`<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 8 8" shape-rendering="crispEdges">${stevePixels}</svg>`)}`;

/** The player's head (the skin's face, pixel-sharp), or a blocky Steve face when there is no skin picture. */
export function Avatar({ name, avatar, size }: { name: string; avatar?: string; size: number }) {
  return <img className="avatar-img" src={avatar || steveFace} width={size} height={size} alt={avatar ? '' : `${name} — default Steve skin`} draggable={false} style={{ borderRadius: Math.round(size * 0.18) }} />;
}
