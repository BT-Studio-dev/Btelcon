import { downloads, downloadUrl } from '../data';
import { Download as DownloadIcon } from '../icons';

// Desktop files come from the beta release. Windows and Android use existing workflow artifact pages, whose ZIPs contain the executables/APKs.
export function DownloadBand() {
  return (
    <section className="dl-band" id="download" aria-labelledby="download-title">
      <div className="container">
        <div className="sec-grid">
          <header className="sec-head">
            <span className="sec-index mono">09</span>
            <h2 id="download-title">Take the client.</h2>
            <p className="sec-lead">Free, with the source on GitHub. Desktop downloads come from the beta release; Android APKs are in the successful PR workflow artifacts.</p>
          </header>

          <div className="sec-body">
            <div className="dl-table">
              {downloads.map((d) => (
                <div className="dl" key={d.id}>
                  <div className="dl-main">
                    <h3>{d.platform}</h3>
                    <p className="dl-systems">{d.systems}</p>
                    <p className="dl-note">{d.note}</p>
                  </div>
                  <div className="dl-file">
                    <a className="mono" href={downloadUrl(d.file, d.url)} download={d.url ? undefined : true}>
                      {d.file}
                    </a>
                    {d.size ? <span className="mono dim">{d.size}</span> : null}
                    {d.checksum ? (
                      <a className="mono dim" href={downloadUrl(`${d.file}.sha256`)}>
                        SHA-256
                      </a>
                    ) : null}
                  </div>
                  <a className="btn btn-primary dl-btn" href={downloadUrl(d.file, d.url)} download={d.url ? undefined : true}>
                    <DownloadIcon />
                    {d.url ? (d.format === '.apk' ? 'Get APK' : 'Get build') : 'Download'}
                  </a>
                </div>
              ))}
            </div>
            <p className="note">
              For online play, you need a Microsoft account that owns Java Edition; a locally named offline single-player profile is also available. Btelcon contains no Minecraft assets or code; everything it draws comes from the copy of the game on your device.
            </p>
          </div>
        </div>
      </div>
    </section>
  );
}
