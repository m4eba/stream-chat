#ifndef SYNC_SCANNER_H
#define SYNC_SCANNER_H

/**
 * Opens the camera to scan the codes the desktop shows. The scanned data goes
 * to SyncManager once all of them are read.
 */
namespace SyncScanner {
// Returns false where there is no scanner, i.e. outside of Android
bool open();
}

#endif // SYNC_SCANNER_H
