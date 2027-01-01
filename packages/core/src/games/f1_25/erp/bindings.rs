use super::ErpBuild;
use crate::content::car_bindings::{self, Used};

impl ErpBuild<'_> {
    /// Takes into `used` the car bindings the ops wrote, each under the addon that last wrote it.
    pub fn car_bindings_written(&self, used: &mut Used) {
        for (erp, archive) in &self.erps {
            for r in archive.written().filter(|r| r.kind() == car_bindings::KIND) {
                let Some(origin) = self.writers.get(&(erp.clone(), r.name.clone())) else {
                    continue;
                };
                if car_bindings::car_of(&r.name).is_none() {
                    continue;
                }
                let addon = origin.split(" (").next().unwrap_or(origin);
                let data = r.fragments.first().map(|f| f.data_within(car_bindings::MAX));
                let lacks = data.and_then(car_bindings::lacks_body) == Some(true);
                used.set(erp, &r.name, addon, lacks);
            }
        }
    }
}
