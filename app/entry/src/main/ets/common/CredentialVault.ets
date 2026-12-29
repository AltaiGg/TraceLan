import { asset } from '@kit.AssetStoreKit';
import { util } from '@kit.ArkTS';

function aliasQuery(alias: string): asset.AssetMap {
  const query: asset.AssetMap = new Map();
  query.set(asset.Tag.ALIAS, new util.TextEncoder().encodeInto(alias));
  return query;
}

export async function saveCredential(alias: string, value: string): Promise<void> {
  const attributes = aliasQuery(alias);
  const secret = new util.TextEncoder().encodeInto(value);
  attributes.set(asset.Tag.SECRET, secret);
  attributes.set(asset.Tag.ACCESSIBILITY, asset.Accessibility.DEVICE_UNLOCKED);
  attributes.set(asset.Tag.REQUIRE_PASSWORD_SET, true);
  attributes.set(asset.Tag.CONFLICT_RESOLUTION, asset.ConflictResolution.OVERWRITE);
  try { await asset.add(attributes); } finally { secret.fill(0); }
}

export async function readCredential(alias: string): Promise<string> {
  const query = aliasQuery(alias);
  query.set(asset.Tag.RETURN_TYPE, asset.ReturnType.ALL);
  const rows = await asset.query(query);
  const secret = rows[0]?.get(asset.Tag.SECRET);
  if (!(secret instanceof Uint8Array)) throw new Error('没有可读取的密钥');
  try { return util.TextDecoder.create('utf-8').decodeWithStream(secret); } finally { secret.fill(0); }
}

export async function removeCredential(alias: string): Promise<void> {
  await asset.remove(aliasQuery(alias));
}
