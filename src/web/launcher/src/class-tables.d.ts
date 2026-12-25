declare module "launcher-class-tables" {
  const tables: Parameters<typeof import("cn/engine").createCn>[0]
  export default tables
}
