declare module "launcher-class-tables" {
  import type { createCn } from "cn/engine"
  const tables: Parameters<typeof createCn>[0]
  export default tables
}
